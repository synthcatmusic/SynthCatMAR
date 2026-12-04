"""Source-level check of the Phase 8 registered ID schema, not a loaded VST3."""
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[3]
EQ = ROOT / 'Source/DSP/EQ'

def check(ok, reason):
    if not ok:
        raise SystemExit('FAIL: ' + reason)

def field_ids(source, array):
    block = re.search(array + r'\{\{(.*?)\}\};', source, re.S)
    check(block is not None, 'missing ' + array)
    return re.findall(r'\{\s*"([a-z0-9_]+)"', block.group(1))

def hash32(s):
    # JUCE 8.0.8 String::hashCode and VST3ClientExtensions::convertJuceParameterId.
    result = 0
    for c in s:
        result = (31 * result + ord(c)) & 0xffffffff
    return result

def main():
    params = (ROOT / 'Source/Parameters.h').read_text(encoding="utf-8")
    host = (EQ / 'EQHostControls.h').read_text(encoding="utf-8")
    fixed = (EQ / 'FixedEQHostControls.h').read_text(encoding="utf-8")
    auto = (EQ / 'AutomaticEQHostControls.h').read_text(encoding="utf-8")
    registration = (EQ / 'EQHostParameters.cpp').read_text(encoding="utf-8")
    legacy = re.findall(r'"([a-z0-9_]+)"', re.search(r'namespace id\s*\{(.*?)\n    \}', params, re.S).group(1))
    check(legacy == (Path(__file__).parent / 'legacy_ids_phase8_base.txt').read_text(encoding="utf-8").splitlines(), 'legacy IDs differ from original Phase 8 base')
    def symbol_id(source, symbol):
        match = re.search(r'\b' + symbol + r'\s*=\s*"([a-z0-9_]+)"', source)
        check(match is not None, 'missing ' + symbol)
        return match.group(1)
    fields, fixed_fields, regions = field_ids(host,'hostFields'), field_ids(fixed,'fixedFields'), field_ids(fixed,'spFields')
    check((len(fields),len(fixed_fields),len(regions)) == (20,5,14), 'unexpected field counts')
    check('"eq_band_"+juce::String(static_cast<int>(i+1)).paddedLeft(\'0\',2)+"_"+hostFields[f].id' in registration, 'band naming implementation changed; review script')
    check('"eq_spectral_band_"+juce::String(static_cast<int>(i+1)).paddedLeft(\'0\',2)+"_"+spFields[f].id' in registration, 'region naming implementation changed; review script')
    eq = [symbol_id(host,'hostBypassId'),symbol_id(host,'hostPhaseId')]
    eq += [f'eq_band_{i:02}_{f}' for i in range(1,25) for f in fields]
    eq += fixed_fields + [f'eq_spectral_band_{i:02}_{f}' for i in range(1,25) for f in regions]
    eq += [symbol_id(auto,'hostBudgetId')]
    check('"eq_band_"+juce::String(static_cast<int>(i+1)).paddedLeft(\'0\',2)+"_spectral_mode"' in registration, "spectral node naming changed")
    eq += [f"eq_band_{i:02}_spectral_mode" for i in range(1,25)]
    header = (EQ / 'EQHostParameters.h').read_text(encoding='utf-8')
    check('ParameterID{hostAutoGainId,13}' in registration, 'Auto Gain registration missing')
    eq += [symbol_id(header,'hostAutoGainId')]
    ids = legacy + eq
    check((len(legacy),len(eq),len(ids)) == (78,849,927),'unexpected total count')
    for mask in (0xffffffff,0x7fffffff):
        seen = {}
        for id in ids:
            h = hash32(id) & mask
            check(h not in seen, f'collision: {id}, {seen.get(h)}')
            check(h not in (0x70727374, 0x62797073), f'reserved VST3 ID: {id}')
            seen[h] = id
        print(f'PASS {len(seen)} unique hashes (mask {mask:08x})')
    check(len(set(ids)) == len(ids), 'duplicate text ID')
    cmake = (ROOT / 'CMakeLists.txt').read_text(encoding="utf-8")
    for pattern in [r'project\(SynthCatMasteringToolkit VERSION 0\.7\.1\b',r'PLUGIN_MANUFACTURER_CODE\s+SyCt\b',r'PLUGIN_CODE\s+SCmt\b',r'PRODUCT_NAME\s+"SynthCat Mastering Toolkit"',r'JUCE_VST3_CAN_REPLACE_VST2=0']:
        check(re.search(pattern, cmake) is not None, 'identity changed: ' + pattern)
    print('PASS 78 legacy IDs, 849 EQ IDs, identity constants')
    if len(sys.argv)>1:
        Path(sys.argv[1]).write_text('\n'.join(f'{i}\t{hash32(i):08x}\t{hash32(i)&0x7fffffff:08x}' for i in ids)+'\n', encoding="utf-8")

if __name__ == '__main__':
    main()

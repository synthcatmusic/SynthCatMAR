#pragma once
#include "AnalogMatchedBiquad.h"
namespace synthcat::eq {
// Research only: off-audio-thread constrained magnitude design.
namespace anchored {
using L=long double; using C=std::complex<L>;
constexpr L pi=3.141592653589793238462643383279502884L;
inline C analog(Settings s,L r) noexcept {
 const L A=std::pow(10.L,L(s.gainDb)/40),q=s.q; const C p(0,r),p2=p*p;
 if(s.shape==Shape::bell)return (p2+A/q*p+1.L)/(p2+1.L/(A*q)*p+1.L);
 const L k=std::sqrt((A+1/A)*(1/L(s.shelfSlope)-1)+2);
 if(s.shape==Shape::lowShelf)return A*(p2+std::sqrt(A)*k*p+A)/(A*p2+std::sqrt(A)*k*p+1.L);
 return A*(A*p2+std::sqrt(A)*k*p+1.L)/(p2+std::sqrt(A)*k*p+A);
}
inline bool fit(L a1,L a2,L w,L dc,L mid,L ny,Coeff& out) noexcept {
 const L d0=1+a1+a2,dn=1-a1+a2;
 if(d0<=0||dn<=0||std::abs(a2)>=1)return false;
 const L t=std::sin(w/2),u=t*t,sw=std::sin(w),U=dc*d0,V=ny*dn;
 const L dr=d0*(1-u)-dn*u,di=(1-a2)*sw,br=U*(1-u)-V*u;
 const L rad=mid*mid*(dr*dr+di*di)-br*br;
 if(!(rad>0)||!(sw>0))return false;
 const L diff=std::sqrt(rad)/sw,sum=(U+V)/2;
 Coeff c{double((sum+diff)/2),double((U-V)/2),double((sum-diff)/2),double(a1),double(a2)};
 if(!(c.b0>0)||!stable(c)||!stable(Coeff{1,0,0,c.b1/c.b0,c.b2/c.b0}))return false;
 out=c;return true;
}
inline Coeff invert(Coeff c) noexcept {return {1/c.b0,c.a1/c.b0,c.a2/c.b0,c.b1/c.b0,c.b2/c.b0};}
}
inline bool designAnalogAnchored(double fs,Settings s,Coeff& out) noexcept {
 using namespace anchored; Coeff rbj,mz;
 if(!design(fs,s,rbj)||!designAnalogMatched(fs,s,mz))return false;
 if(s.gainDb==0){out={};return true;}
 const bool cut=s.gainDb<0;
 if(cut){s.gainDb=-s.gainDb;if(!design(fs,s,rbj)||!designAnalogMatched(fs,s,mz))return false;}
 const L f0=effectiveHz(fs,s.hz),w=2*pi*f0/fs;
 const L dc=std::abs(analog(s,0)),mid=std::abs(analog(s,1)),ny=std::abs(analog(s,L(fs)/(2*f0)));
 constexpr int n=48;std::array<L,n> cs{},ss{};std::array<C,n> ref{};
 for(int i=0;i<n;++i){const L f=i<32?10*std::exp(L(i)/31*std::log(L(.49)*fs/10)):std::clamp(f0*std::exp2(L(i-39)/4),L(10),L(.49)*fs);
 const L omega=2*pi*f/fs;cs[i]=std::cos(omega);ss[i]=std::sin(omega);ref[i]=analog(s,f/f0);}
 const auto score=[&](Coeff c){L cost=0;for(int i=0;i<n;++i){const C h=C((L(c.b0)+c.b2)*cs[i]+c.b1,(L(c.b0)-c.b2)*ss[i])/C((1+L(c.a2))*cs[i]+c.a1,(1-L(c.a2))*ss[i]);const C v=h/ref[i];const L m=std::log(std::abs(v)),p=std::arg(v);cost+=m*m+p*p;}return cost;};
 L best=1e100L;Coeff chosen;bool found=false;
 const auto trial=[&](L a1,L a2){Coeff c;if(!fit(a1,a2,w,dc,mid,ny,c))return;const L cost=score(c);if(cost<best){best=cost;chosen=c;found=true;}};
 for(int i=0;i<=8;++i){const L t=L(i)/8;trial((1-t)*rbj.a1+t*mz.a1,(1-t)*rbj.a2+t*mz.a2);}
 if(found)for(L step:{.5L,.25L,.125L,.0625L}){const L d0=1+L(chosen.a1)+chosen.a2,dn=1-L(chosen.a1)+chosen.a2;for(int i=-1;i<=1;++i)for(int j=-1;j<=1;++j){if(i==0&&j==0)continue;const L x=d0*std::exp(step*i),y=dn*std::exp(step*j);trial((x-y)/2,(x+y)/2-1);}}
 if(!found)return false;
 const Coeff result=cut?invert(chosen):chosen;
 if(!stable(result)||!stable(Coeff{1,0,0,result.b1/result.b0,result.b2/result.b0}))return false;
 out=result;return true;
}
}

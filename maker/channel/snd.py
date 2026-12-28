# SPDX-License-Identifier: GPL-3.0-only
# snd.py: the sound of the channel, our own (needs numpy): intro.raw and loop.raw, 32000 Hz, stereo, 16 bits
import numpy as np
r=32000; g=np.random.default_rng(3)
def low(x,a):
    y=np.empty_like(x); s=0.
    for i,v in enumerate(x): s+=a*(v-s); y[i]=s
    return y
def bed(n,off=0): # night in a jungle: a dark chord, wind and crickets, the same at both ends of its 8 seconds
    t=np.arange(n)/r; T=n/r; f=lambda hz: round(hz*T)/T
    d=sum(a*np.sin(2*np.pi*f(h)*t+p) for h,a,p in ((55,.5,0),(65.4,.22,1),(82.4,.2,2),(110,.1,3)))*(.8+.2*np.sin(2*np.pi*t*2/T))
    N=np.fft.rfft(g.standard_normal(n)); fr=np.fft.rfftfreq(n,1/r); w=np.fft.irfft(N*np.exp(-((np.log2(np.maximum(fr,1)/420))**2)/1.2),n); w/=np.abs(w).max()
    c=np.sin(2*np.pi*f(4300)*t)*np.maximum(0,np.sin(2*np.pi*f(17)*t))**3*(np.sin(2*np.pi*t*8/T)>.35)
    k=np.hanning(801); k/=k.sum(); c=np.convolve(np.concatenate([c[-400:],c,c[:400]]),k*0+np.eye(1,801,400)[0],'valid')
    return .30*d+.16*w*(.6+.4*np.sin(2*np.pi*t*3/T+1)),.035*c
def drum(n,hz=62): t=np.arange(n)/r; return np.sin(2*np.pi*(hz*t+16*(1-np.exp(-t*24))/24*2))*np.exp(-t*4.2)
n=8*r; a,c=bed(n); L=np.stack([a+c,a+np.roll(c,r//3)*.8],1)
for at,v in ((0,.5),(.35,.32),(2,.42),(4,.5),(4.35,.32),(6,.42),(6.7,.26),(7.05,.3)):
    d=drum(int(1.2*r))*v; i=(int(at*r)+np.arange(len(d)))%n; L[i]+=d[:,None]
I=L[-2*r//1:].copy()*0; m=int(1.0*r)//14*14; ln=n//14*14
s=L[:ln]; intro=np.stack([s[-m:,0],s[-m:,1]],1)*np.linspace(0,1,m)[:,None]**2
k=.62/np.abs(L).max()
for nm,x in (('intro',intro),('loop',s)): (np.clip(x*k,-1,1)*32767).astype('<i2').tofile(nm+'.raw'); print(nm,len(x)/r)

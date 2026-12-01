# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 quietsilicon
"""Optimal-parse LZ4 block encoder (same block format the stub's bounded
s2_decompress reads). Deterministic; ends with a literal-only sequence."""
import struct
def _ext(n):return 0 if n<15 else 1+(n-15)//255
def compress(src,max_chain=4096):
    n=len(src);best=[0]*(n+1);choice=[None]*(n+1)
    # longest match at each position (any offset <= 65535)
    heads={};longest=[(0,0)]*n
    for i in range(n):
        if i+4<=n:
            key=src[i:i+4];cand=heads.get(key)
            if cand is not None:
                bl=0;bd=0;cnt=0
                for j in reversed(cand):
                    if i-j>65535:break
                    cnt+=1
                    if cnt>max_chain:break
                    l=4
                    # extend (overlap allowed: byte-by-byte semantics)
                    while i+l<n and src[j+l]==src[i+l]:l+=1
                    if l>bl:bl=l;bd=i-j
                    if i+l==n:break
                longest[i]=(bl,bd)
            heads.setdefault(key,[]).append(i)
    INF=1<<60;best=[INF]*(n+1);best[n]=1   # final token
    for i in range(n-1,-1,-1):
        c=best[i+1]+1;ch=None
        bl,bd=longest[i]
        for L in range(4,bl+1):
            v=3+_ext(L-4)+best[i+L]
            if v<c:c=v;ch=(L,bd)
        best[i]=c;choice[i]=ch
    out=bytearray();i=0;anchor=0
    def length(v):
        while v>=255:out.append(255);v-=255
        out.append(v)
    while i<n:
        ch=choice[i]
        if ch is None:i+=1;continue
        L,d=ch;lit=i-anchor
        out.append((min(lit,15)<<4)|min(L-4,15))
        if lit>=15:length(lit-15)
        out+=src[anchor:i];out+=struct.pack('<H',d)
        if L-4>=15:length(L-19)
        i+=L;anchor=i
    lit=n-anchor;out.append(min(lit,15)<<4)
    if lit>=15:length(lit-15)
    out+=src[anchor:]
    return bytes(out)
def decompress(data,size):
    """Python port of slot2_decompress.h s2_decompress (same bounds)."""
    out=bytearray();at=0
    while at<len(data):
        t=data[at];at+=1;lit=t>>4;m=(t&15)+4
        if lit==15:
            while True:
                v=data[at];at+=1;lit+=v
                if v!=255:break
        out+=data[at:at+lit];at+=lit
        if at==len(data):
            assert len(out)==size;return bytes(out)
        d=data[at]|data[at+1]<<8;at+=2;assert 0<d<=len(out)
        if (t&15)==15:
            while True:
                v=data[at];at+=1;m+=v
                if v!=255:break
        for _ in range(m):out.append(out[-d])
        assert len(out)<=size
    raise ValueError('no terminal literal sequence')

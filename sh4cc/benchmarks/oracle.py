import hashlib,struct,zlib

def expected_words(name):
    if name=='arc4':return list(bytes.fromhex('bbf316e8d940af0ad3'))
    if name=='crc32':return [zlib.crc32(b'123456789')]
    if name=='sieve':
        nums=[x for x in range(2,201) if all(x%d for d in range(2,int(x**.5)+1))]
        return [len(nums),sum(nums)]
    if name=='quicksort':return [i*17 for i in range(16)]
    if name=='matrix':
        return [sum((row+k)*(k-col) for k in range(8)) & 0xffffffff
                for i in range(16) for row,col in [divmod(i*4,8)]]
    if name=='prng_mix':
        x=12345;out=[]
        for _ in range(16):
            for i in range(64):
                x=(x*109+89)&32767;shift=i&7
                x=(((x<<shift)&32767)^(x>>(shift+1))^(i*37))&32767
            out.append(x)
        return out
    if name=='md5':
        return list(struct.unpack('<4I',hashlib.md5(b'').digest())+struct.unpack('<4I',hashlib.md5(b'abc').digest()))
    if name=='sha256':return list(struct.unpack('>8I',hashlib.sha256(b'abc').digest()))
    if name=='division':
        pairs=[(53,6),(-53,6),(53,-6),(-53,-6),(123456789,12345),(-123456789,12345),(2147483647,3),(-2147483647,7)]
        out=[]
        for a,b in pairs:
            q=(abs(a)//abs(b))*(-1 if (a<0)!=(b<0) else 1)
            out.extend([q & 0xffffffff,(a-q*b) & 0xffffffff])
        return out
    raise ValueError(name)

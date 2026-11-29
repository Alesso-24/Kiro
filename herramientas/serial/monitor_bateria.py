import serial,time,re,sys
s=None
drops=0
def op():
    global s
    try: s=serial.Serial('COM6',115200,timeout=0.3); return True
    except Exception: s=None; return False
op()
t0=time.time(); nextq=0; bats=[]; fps=[]; rend=[]; resets=0; rebirth=0; ids=set(); adc=[]; lastup=None
buf=""
while time.time()-t0<540:
    try:
        if s is None:
            time.sleep(1)
            if not op(): continue
        if time.time()>=nextq:
            s.write(b'V'); time.sleep(0.2); s.write(b'B'); time.sleep(0.2); s.write(b'?'); nextq=time.time()+30
        d=s.read(2000).decode(errors='replace')
    except Exception:
        drops+=1; s=None; nextq=0; continue
    for l in d.splitlines():
        m=re.match(r'\[BAT\] ([\d.]+) V\s+(\d+) %.*cargando=(\d).*up=(\d+)s',l)
        if m:
            v,p,c,up=float(m[1]),int(m[2]),int(m[3]),int(m[4])
            if lastup is not None and up<lastup: resets+=1
            lastup=up; bats.append((round(time.time()-t0),v,p,c))
        m=re.match(r'\[PERF\] (\d+) fps \| render avg (\d+) us max (\d+)',l)
        if m: fps.append(int(m[1])); rend.append(int(m[3]))
        if 'renacer' in l: rebirth+=1
        m=re.match(r'\[ADC\].*GPIO29 raw=(\d+).*bat=([\d.]+) V',l)
        if m: adc.append(float(m[2]))
        if l.startswith('[ID]'): ids.add(l)
print("BAT (t seg, V, %, cargando):"); [print("  ",b) for b in bats[::3]]
print("ADC XIAO bat V: min %.3f max %.3f"%(min(adc),max(adc)) if adc else "sin ADC")
print("subida total: %+.3f V en %d s"%(bats[-1][1]-bats[0][1], bats[-1][0]-bats[0][0]) if len(bats)>1 else "")
print("fps: min %d  mediana %d  (muestras %d)"%(min(fps),sorted(fps)[len(fps)//2],len(fps)) if fps else "sin PERF")
print("render max peor: %d us"%max(rend) if rend else "")
print("caidas del puerto USB:",drops,"| reinicios detectados:",resets,"| renacimientos:",rebirth)
print("IDs:",ids)

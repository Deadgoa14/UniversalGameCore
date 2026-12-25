"""Generate original CC0 demonstration tones in Saved for Unreal's importer."""
import math, wave, struct
from pathlib import Path
path=Path(__file__).resolve().parents[1]/'Saved'
def write(name, length, notes, level):
    rate=24000
    with wave.open(str(path/(name+'.wav')),'wb') as f:
        f.setparams((1,2,rate,0,'NONE','NONE'))
        samples=[]
        for i in range(round(length*rate)):
            t=i/rate
            s=0
            for start,hz,duration in notes:
                x=t-start
                if 0<=x<duration:
                    s+=math.sin(math.pi*x/duration)**.6*(math.sin(2*math.pi*hz*x)+.14*math.sin(4*math.pi*hz*x))*math.exp(-1.9*x/duration)
            samples.append(round(min(1,max(-1,s*level))*32767))
        f.writeframes(struct.pack('<'+'h'*len(samples),*samples))
notes=[]
for k,chord in enumerate([(146.83,220,277.18,329.63),(123.47,185,246.94,293.66),(98,146.83,220,293.66),(110,164.81,246.94,329.63)]):
    notes.extend((k*4+j*.32,hz,4-j*.32) for j,hz in enumerate(chord))
    notes.extend((k*4+1+j*.63,hz*2,1.4) for j,hz in enumerate(chord[1:]))
write('Ambience',16,notes,.083)
write('Pickup',.68,[(0,659.25,.42),(.09,987.77,.5),(.17,1318.51,.51)],.23)

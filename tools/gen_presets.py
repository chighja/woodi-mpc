#!/usr/bin/env python3
"""Cumulus factory presets -> plugins/Cumulus/src/presets.inc (levels from volumes.json)."""
import json, os, sys
OUT = sys.argv[1] if len(sys.argv) > 1 else "/home/claude/mpc-plugin-builder-sdk/plugins/Cumulus/src/presets.inc"
VOLF = os.path.join(os.path.dirname(os.path.abspath(__file__)), "volumes.json")
vols = json.load(open(VOLF)) if os.path.exists(VOLF) else {}
SEC = ["0", "1", "2", "3", "4", "5"]           # bass cello viola violin trumpet horn
K = {  # shorthand -> enum
 "form":"kFormant","flt":"kFilter","res":"kReso","age":"kAge","sa":"kStrAtk","sr":"kStrRel","ba":"kBassAtk","br":"kBassRel",
 "ha":"kBrsAtk","hr":"kBrsRel","split":"kSplit","tune":"kTune","vr":"kVibRate","vd":"kVibDepth","vdl":"kVibDelay",
 "em":"kEnsMix","esr":"kEnsSlowRate","esd":"kEnsSlowDepth","efr":"kEnsFastRate","efd":"kEnsFastDepth","ew":"kEnsWidth","vel":"kVelSens",
 "eql":"kEqLow","eqm":"kEqMid","eqh":"kEqHigh","phr":"kPhRate","phd":"kPhDepth","phm":"kPhMix","chs":"kChSpeed","chd":"kChDepth","chm":"kChMix",
 "dlt":"kDlTime","dlf":"kDlFb","dlm":"kDlMix","rvd":"kRvDecay","rvm":"kRvMix","fa":"kFlavAmt","vol":"kVolume",
}
BOOLS = {"eq":"kEqOn","ph":"kPhOn","ch":"kChOn","dl":"kDlOn","rv":"kRvOn"}
ENS = {"off":0,"mk1":1,"mk2":2}; KEYS = {"layer":0,"split":1}
RV = {"room":0,"hall":1,"plate":2,"shim":3}; FL = {"off":0,"radio":1,"phone":2,"tape":3}
progs = []
def P(name, lv=(0,0,0,80,0,0), tone=None, pan=None, ens="mk1", keys="layer", rv=None, fl="off", **kw):
    d = {}
    for i, v in enumerate(lv): d["kVol%d" % i] = float(v)
    if tone:
        for i, v in enumerate(tone): d["kTone%d" % i] = float(v)
    if pan:
        for i, v in enumerate(pan): d["kPan%d" % i] = float(v)
    d["kEnsMode"] = ENS[ens]; d["kKeys"] = KEYS[keys]; d["kFlavMode"] = FL[fl]
    if rv: d["kRvOn"] = 1.0; d["kRvType"] = RV[rv]
    for k, v in kw.items():
        if k in BOOLS: d[BOOLS[k]] = 1.0 if v else 0.0
        else: d[K[k]] = float(v)
    progs.append((name, d))

# ---- Classic strings -------------------------------------------------------------------------------------------
P("Solina Classic", lv=(0,0,60,90,0,0), age=25, rv="plate", rvm=18, rvd=1.8)
P("Full Section", lv=(0,45,60,85,0,0), age=22, em=75, rv="plate", rvm=20)
P("Violins Only", lv=(0,0,0,95,0,0), age=15, em=65)
P("Viola Warm", lv=(0,0,90,35,0,0), form=38, age=30, rv="room", rvm=18)
P("Cello Section", lv=(0,95,40,0,0,0), form=42, age=25, sa=70, rv="hall", rvm=20)
P("Chamber Strings", lv=(0,30,70,70,0,0), form=48, sa=18, em=45, esd=35, rv="room", rvm=22, rvd=1.2)
P("Orchestra Swell", lv=(0,50,65,80,0,0), sa=900, sr=700, age=15, rv="hall", rvm=28, rvd=3.5)
P("Slow Bow", lv=(0,40,60,85,0,0), sa=1400, sr=1200, age=20, em=80, esr=0.35, rv="hall", rvm=25, rvd=3.2)
P("Staccato Bow", lv=(0,35,60,85,0,0), sa=4, sr=70, em=40, rv="room", rvm=15)
P("Pizz-ish Pad", lv=(0,20,55,90,0,0), sa=3, sr=120, form=70, flt=7000, em=30, dl=True, dlt=300, dlf=30, dlm=18)
P("Solina Mk2", lv=(0,0,60,90,0,0), ens="mk2", em=80, esd=70, age=30, rv="plate", rvm=20)
P("Wide Ensemble", lv=(0,40,60,85,0,0), em=100, esd=75, efd=55, ew=100, age=20)
P("Dry Strings", lv=(0,40,60,85,0,0), ens="off", age=10)
P("Vibrato Strings", lv=(0,40,60,85,0,0), vd=40, vr=5.8, vdl=450, age=20, rv="plate", rvm=18)
P("Tremulant Pad", lv=(0,30,55,80,0,0), vd=55, vr=7.5, vdl=200, age=35, em=70)
P("Mellow Violins", lv=(0,0,30,90,0,0), flt=5200, form=40, age=40, rv="hall", rvm=22)
P("Bright Violins", lv=(0,0,0,100,0,0), form=75, flt=18000, age=0, rv="plate", rvm=15)
P("High Strings", lv=(0,0,20,100,0,0), tone=(50,50,50,70,50,50), form=70, ew=100, rv="hall", rvm=18)
# ---- Layered / Split -------------------------------------------------------------------------------------------
P("Bass & Strings", lv=(80,50,55,85,0,0), keys="split", split=55, age=25, rv="plate", rvm=15)
P("Split Cello Low", lv=(40,95,50,80,0,0), keys="split", split=52, rv="hall", rvm=18)
P("Contrabass Split", lv=(95,0,40,85,0,0), keys="split", split=48, ba=8, br=140, rv="room", rvm=15)
P("Orchestra Split", lv=(70,60,60,85,40,0), keys="split", split=57, sa=120, rv="hall", rvm=24, rvd=3.0)
P("Walking Bass Layer", lv=(100,40,0,0,0,0), ba=5, br=90, tone=(60,55,50,50,50,50), age=15, ens="off")
P("String Bass", lv=(100,70,0,0,0,0), ba=10, br=160, flt=3500, age=25, ens="mk1", em=25)
P("Low Strings Drone", lv=(90,80,45,0,0,0), sa=600, sr=900, ba=400, form=35, age=35, rv="hall", rvm=26, rvd=3.8)
# ---- Brass -----------------------------------------------------------------------------------------------------
P("Solina Brass", lv=(0,0,0,0,90,60), ha=30, hr=110, age=20, rv="plate", rvm=15)
P("Horn Section", lv=(0,0,0,0,25,95), ha=45, hr=160, form=40, age=25, rv="hall", rvm=20)
P("Trumpet Lead", lv=(0,0,0,0,100,0), ha=15, hr=90, form=62, vd=25, vdl=350, ens="off", rv="room", rvm=15)
P("Brass Swell", lv=(0,0,0,0,80,80), ha=700, hr=400, form=45, em=50, rv="hall", rvm=24)
P("Brass Stabs", lv=(0,30,0,0,90,70), ha=4, hr=70, ba=4, br=60, form=60, rv="room", rvm=14, em=30)
P("Strings + Brass", lv=(0,35,50,75,70,50), sa=60, ha=40, rv="hall", rvm=22)
P("Big Band Pad", lv=(40,40,45,55,85,75), ha=25, sa=45, em=50, rv="plate", rvm=18)
P("Funk Horns", lv=(0,0,0,0,95,85), ha=3, hr=55, form=68, ens="off", ch=True, chm=25, chd=30, rv="room", rvm=10)
P("Muted Brass", lv=(0,0,0,0,70,35), form=28, flt=3400, ha=25, hr=120, rv="room", rvm=16)
P("Horn Pad", lv=(0,0,20,0,0,100), ha=300, hr=500, form=36, age=35, em=70, rv="hall", rvm=26, rvd=3.2)
# ---- Pads / Atmospheres ----------------------------------------------------------------------------------------
P("Warm Pad", lv=(0,45,70,50,0,40), sa=700, sr=900, ha=700, hr=900, form=36, flt=6000, age=30, em=85, rv="hall", rvm=26, rvd=3.5)
P("Glass Pad", lv=(0,0,30,100,0,0), sa=500, sr=900, form=80, flt=16000, age=5, em=90, ew=100, rv="shim", rvm=30, rvd=3.5)
P("Dreamer", lv=(0,30,60,80,0,0), sa=1100, sr=1800, age=40, em=90, esr=0.3, ph=True, phr=0.18, phm=35, rv="hall", rvm=32, rvd=4.5)
P("Sunrise", lv=(0,40,60,85,0,30), sa=2200, sr=1800, ha=2400, form=55, em=85, rv="hall", rvm=30, rvd=4.0)
P("Choir-ish", lv=(0,0,80,20,0,70), form=30, sa=420, ha=420, sr=600, hr=600, age=25, rv="hall", rvm=28, rvd=3.5)
P("Ocean Floor", lv=(100,60,40,0,0,0), sa=1500, ba=1200, sr=2200, br=2400, form=22, flt=2800, age=45, rv="hall", rvm=35, rvd=5.5)
P("Space Strings", lv=(0,35,55,85,0,0), sa=900, sr=1500, ph=True, phr=0.12, phd=85, phm=55, em=70, dl=True, dlt=520, dlf=45, dlm=28, rv="shim", rvm=25)
P("Frozen Lake", lv=(0,0,40,100,0,0), sa=1600, sr=3000, form=75, age=10, em=100, ew=100, dl=True, dlt=640, dlf=50, dlm=30, rv="shim", rvm=35, rvd=5.0)
P("Sleepwalk", lv=(30,50,65,60,0,0), sa=800, sr=1000, vd=30, vr=4.5, vdl=600, age=50, em=80, rv="plate", rvm=28, rvd=3.4)
P("Night Drive", lv=(50,40,55,70,0,0), sa=300, sr=500, age=35, ph=True, phr=0.22, phm=40, dl=True, dlt=440, dlf=35, dlm=22, rv="plate", rvm=24)
P("Cathedral", lv=(70,50,50,50,0,70), sa=500, ha=500, sr=1200, hr=1200, form=40, em=70, rv="hall", rvm=40, rvd=6.5)
P("Aurora", lv=(0,30,50,90,0,30), sa=1200, sr=2400, form=70, ph=True, phr=0.1, phm=40, em=90, ew=100, rv="shim", rvm=28, rvd=4.0)
# ---- Vintage / Lo-fi -------------------------------------------------------------------------------------------
P("Old Radio Strings", lv=(0,35,60,85,0,0), age=60, fl="radio", fa=70, rv="room", rvm=15)
P("Telephone Pad", lv=(0,30,60,80,0,0), age=55, fl="phone", fa=85, sa=250, sr=500)
P("Tape Warble", lv=(0,40,60,85,0,0), age=70, fl="tape", fa=75, vd=18, vr=0.9, vdl=0, rv="plate", rvm=20)
P("Basement Tape", lv=(30,45,60,70,0,0), age=80, fl="tape", fa=95, flt=5000, rv="room", rvm=18)
P("1975", lv=(0,35,60,85,0,0), age=50, ph=True, phr=0.28, phm=45, rv="plate", rvm=20, eq=True, eqh=-3)
P("Disco Strings", lv=(0,40,55,95,0,0), age=20, sa=18, sr=300, ph=True, phr=0.4, phd=65, phm=50, eq=True, eqh=2, rv="room", rvm=12)
P("Dusty Attic", lv=(40,50,50,60,0,0), age=90, flt=4200, fl="tape", fa=60, rv="room", rvm=20)
P("Cassette Choir", lv=(0,0,70,30,0,60), age=75, fl="tape", fa=85, form=34, sa=300, ha=300, rv="plate", rvm=24)
P("Vinyl Rainy Day", lv=(0,30,70,50,0,0), age=85, fl="radio", fa=45, flt=6000, rv="hall", rvm=22)
P("AM Static Pad", lv=(0,40,60,80,0,0), age=100, fl="radio", fa=100, sa=600, sr=900, rv="room", rvm=20)
P("Chorus Machine", lv=(0,40,60,85,0,0), ens="off", ch=True, chm=70, chd=65, chs=0.8, age=30, rv="plate", rvm=15)
P("Phase Machine", lv=(0,0,60,90,0,0), ens="mk1", em=40, ph=True, phr=0.5, phd=90, phm=65, age=25)
# ---- Cinematic / Hybrid ----------------------------------------------------------------------------------------
P("Epic Rise", lv=(70,60,60,85,50,40), sa=2600, ba=2000, ha=2800, sr=2000, br=2000, hr=2000, em=80, rv="hall", rvm=34, rvd=5.5)
P("Tension", lv=(90,50,30,70,0,0), sa=1800, ba=1800, sr=2500, br=2500, form=28, res=35, flt=4500, age=55, vd=45, vr=6.5, vdl=800, rv="hall", rvm=30, rvd=5.0)
P("Hero Theme", lv=(40,50,60,90,60,60), sa=50, ha=60, em=70, rv="hall", rvm=26, rvd=3.4)
P("Lament", lv=(0,90,60,40,0,0), form=35, sa=350, vd=40, vr=5.2, vdl=500, age=35, rv="hall", rvm=28, rvd=4.0)
P("Memory", lv=(0,35,70,60,0,0), sa=450, sr=1200, age=55, fl="tape", fa=35, dl=True, dlt=480, dlf=40, dlm=25, rv="plate", rvm=24)
P("Ghost Choir", lv=(0,0,50,40,0,90), sa=900, ha=900, sr=2400, hr=2400, form=32, age=60, ph=True, phr=0.15, phm=30, rv="shim", rvm=30, rvd=4.5)
P("Final Chord", lv=(80,60,60,90,60,60), sa=200, ba=100, ha=200, sr=3500, br=3500, hr=3500, em=85, rv="hall", rvm=32, rvd=6.0)
P("Waking Up", lv=(0,40,60,80,0,20), sa=3000, sr=2200, ha=3000, form=45, age=25, em=75, rv="plate", rvm=26)
# ---- Synthy / Modern -------------------------------------------------------------------------------------------
P("Super Saw Strings", lv=(0,60,0,100,0,0), age=0, em=100, esd=80, efd=70, ew=100, flt=20000, rv="plate", rvm=18)
P("Resonant Sweep", lv=(0,50,50,80,0,0), form=30, res=55, flt=3500, sa=250, em=70, rv="plate", rvm=20)
P("Filtered Wash", lv=(40,50,60,70,0,0), flt=1800, res=30, sa=500, sr=800, em=80, rv="hall", rvm=26, rvd=3.4)
P("Pluck Pad", lv=(0,0,60,90,0,0), sa=2, sr=180, ens="mk2", em=60, dl=True, dlt=280, dlf=35, dlm=26, rv="plate", rvm=16)
P("Synth Brass Strings", lv=(0,30,0,70,95,60), ha=10, sa=15, em=55, ch=True, chm=25, rv="plate", rvm=15)
P("Wide Mono Bass", lv=(100,100,0,0,0,0), ba=4, br=110, ens="off", flt=2500, res=20, eq=True, eql=3, age=0)
P("Octave Shimmer", lv=(0,0,40,100,0,0), sa=300, sr=1200, tone=(50,50,50,65,50,50), rv="shim", rvm=40, rvd=4.0, em=70)
P("Dub Strings", lv=(0,40,60,80,0,0), age=40, sa=30, sr=200, dl=True, dlt=420, dlf=65, dlm=40, rv="plate", rvm=20, eq=True, eql=-3, eqh=-2)
P("Slow Motion", lv=(0,50,50,80,0,0), sa=2600, sr=3000, vd=20, vdl=900, age=35, em=100, esr=0.2, rv="hall", rvm=30, rvd=5.0)
P("Pad Machine", lv=(0,35,65,70,0,35), sa=250, sr=400, ha=250, hr=400, ens="mk2", em=75, rv="plate", rvm=22)

names = [n for n, _ in progs]
assert len(set(names)) == len(names), "duplicate names"
lines = ["// generated by gen_presets.py -- do not edit"]
for i, (n, d) in enumerate(progs):
    d = dict(d)
    d["kVolume"] = float(vols.get(str(i), -3.0))
    def fl(v):
        t = "%g" % v
        return t + ("f" if ("." in t or "e" in t) else ".0f")
    body = ", ".join("{%s, %s}" % (k, fl(v)) for k, v in d.items())
    lines.append('program("%s", {%s});' % (n, body))
open(OUT, "w").write("\n".join(lines) + "\n")
print(len(progs), "programs ->", OUT)

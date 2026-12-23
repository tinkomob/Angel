"""Offline DiffSinger ONNX renderer. No network or Live API calls."""
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import sys
import traceback
import time
from functools import lru_cache
from concurrent.futures import ThreadPoolExecutor

ROOT = Path(__file__).resolve().parent
CACHE = ROOT / "cache"
HOP = 512
VOWELS = set("aa ae ah ao aw ax ay eh er ey ih iy ow oy uh uw a e i o u ee oo uu".split())


def spanish(word, female):
    word = word.translate(str.maketrans("áéíóúü", "aeiouu"))
    mapping = dict(c="k", v="b", z="s", j="hh", h="", x="k s", ñ="ny",
                   ll="y", ch="ch", rr="rr", qu="k", gu="g", y="y")
    mapping.update({"ce":"s e", "ci":"s i", "ge":"hh e", "gi":"hh i"})
    if female:
        mapping.update({"ñ":"N", "ll":"j", "y":"j", "rr":"r", "j":"X", "ge":"X e", "gi":"X i"})
    else:
        mapping.update(e="ee", i="iy", o="oo", u="uu", r="rs", j="hx", ge="hx ee", gi="hx iy")
    out = []
    for c in re.findall("ch|ll|rr|[qg]u(?=[ei])|[cg][ei]|.", word):
        out.extend(mapping.get(c, c).split())
    if word.endswith("y"):
        out[-1:] = ["i" if female else "iy"]
    if not female:
        repl = dict(t="tx", k="kx", p="px", l="lg", e="ee", i="iy")
        out = [repl.get(p,p) for p in out]
    return out


@lru_cache(maxsize=1)
def dictionary():
    # Keep only the first pronunciation, as in cmudict.dict()[word][0].
    import cmudict
    lex = {}
    with cmudict.dict_stream() as data:
        for line in data:
            fields = line.decode("utf8").partition("#")[0].split()
            if len(fields)>1 and not fields[0].endswith(")"):
                lex.setdefault(fields[0],fields[1:])
    return lex


HELD = re.compile(r"([aeiou])\1+")


def sustained(word, lang, female):
    if not HELD.fullmatch(word):
        return None
    if lang:
        return spanish(word[0],female)
    return [dict(a="aa",u="uw",i="iy",e="iy",o="o" if female else "oo")[word[0]]]


def phrase_key(raw):
    return digest(b"Angel-v15-upper3"+raw)


def words(text, lang, female):
    lex = None
    for i, word in enumerate(re.findall(r"[a-z0-9'\u0080-\uffff]+", text.lower())):
        word = word.strip("'").replace("’", "'")
        if not word:
            continue
        held = sustained(word,lang,female)
        if held:
            yield i, held
            continue
        if not lang and lex is None:
            lex = dictionary()
        if lang:
            ph = spanish(re.sub("[^a-záéíóúüñ]","",word), female)
        elif word in lex:
            ph = [p.lower().rstrip("012") if p != "AH0" else "ax" for p in lex[word]]
        else:
            # Unknown names, numbers and abbreviations can still be sung.
            ph = []
            for ch in word:
                key = "zero one two three four five six seven eight nine".split()[int(ch)] if ch in "0123456789" else ch
                if key in lex:
                    ph.extend(p.lower().rstrip("012") for p in lex[key])
        if female and not lang:
            replacements = dict(t="t0",d="d0",r="r0",l="ll",v="w",w="L",y="j")
            ph = [replacements.get(x,x) for x in ph]
        if ph:
            yield i, ph


def score(phones):
    # Assign onset consonants to the following vowel. Keep final consonants.
    vowels = [i for i,p in enumerate(phones) if p in VOWELS or p == "oh"]
    if not vowels:
        phones = phones + ["ah"]
        vowels = [len(phones)-1]
    cuts = [0] + [max(a+1,b-1) for a,b in zip(vowels,vowels[1:])] + [len(phones)]
    dur = [8 if p in ("s","sh","f","z","ch","th","v") else 5 for p in phones]
    for a,b,k in zip(cuts,cuts[1:],vowels):
        dur[k] = max(11, (44 if len(vowels)==1 else 24 if k==vowels[0] else 20) - sum(dur[a:b])+dur[k])
    ranges = [(sum(dur[:a]),sum(dur[:b]),sum(dur[:k]),sum(dur[:k+1]))
              for a,b,k in zip(cuts,cuts[1:],vowels)]
    return phones, dur, ranges


def session(path, gpu):
    import onnxruntime as rt
    rt.disable_telemetry_events()
    opt = rt.SessionOptions()
    opt.intra_op_num_threads = min(5, os.cpu_count() or 2)
    opt.inter_op_num_threads = 1
    opt.add_session_config_entry("session.intra_op.allow_spinning","0")
    opt.log_severity_level = 3
    providers = ["CPUExecutionProvider"]
    if gpu:
        opt.enable_mem_pattern = False
        providers.insert(0,("CUDAExecutionProvider",dict(cudnn_conv_algo_search="HEURISTIC",
                                                        arena_extend_strategy="kSameAsRequested")))
    return rt.InferenceSession(path if isinstance(path,bytes) else str(path), opt, providers=providers)


class SplitVocoder:
    """Schedule the original TIGER oscillator on CPU and its filters on CUDA.

    The long cumulative phase scan is slow on the CUDA provider. Split the
    in-memory session at its single output without editing files or weights.
    """
    def __init__(self,path):
        import onnx
        model=onnx.load(str(path))
        graph=model.graph
        edge="/generator/m_source/l_tanh/Tanh_output_0"
        boundary=next(x for x in graph.value_info if x.name==edge)
        upstream=set([edge])
        for node in reversed(graph.node):
            if upstream.intersection(node.output):
                upstream.update(node.input)
        def partition(front):
            part=onnx.ModelProto()
            part.ir_version=model.ir_version
            part.opset_import.extend(model.opset_import)
            g=part.graph
            g.name="excitation" if front else "filters"
            for node in graph.node:
                if bool(upstream.intersection(node.output))==front:
                    g.node.append(node)
            inputs={x for node in g.node for x in node.input}
            g.initializer.extend(x for x in graph.initializer if x.name in inputs)
            g.input.extend(x for x in graph.input if x.name in inputs)
            if front:
                g.output.append(boundary)
            else:
                g.input.append(boundary)
                g.output.extend(graph.output)
            return session(part.SerializeToString(),not front)
        self.front=partition(True)
        self.back=partition(False)
        self.edge=edge

    def run(self,outputs,feed):
        excitation=self.front.run(None,{"f0":feed["f0"]})[0]
        return self.back.run(outputs,{"mel":feed["mel"],self.edge:excitation})


class Singer:
    def __init__(self, female, expression, gpu):
        def load(path):
            return session(path,gpu)
        self.female = female
        self.expression = expression
        if female:
            folder = next((ROOT/"LIEE").glob("*/dsconfig.yaml")).parent
            self.ids = json.loads(next(folder.glob("*.phonemes.json")).read_text())
            self.model = load(next(folder.glob("*.onnx")))
            self.vocoder = load(next((folder/"dsvocoder").glob("pc_*.onnx")))
            var = folder/"dsvariance"
            self.varids = json.loads(next(var.glob("*.phonemes.json")).read_text())
            self.encoder = load(next(var.glob("*.linguistic.onnx")))
            self.variance = load(next(var.glob("*.variance.onnx")))
        else:
            folder = ROOT/"TIGER"/"dsacoustic"
            self.ids = {p:i for i,p in enumerate((folder/"phonemes.txt").read_text().split())}
            self.model = load(folder/"acoustic.onnx")
            voc = ROOT/"TIGER"/"dsvocoder"/"tgm_hifigan.onnx"
            try:
                self.vocoder = SplitVocoder(voc) if gpu else load(voc)
            except Exception:
                self.vocoder = load(voc)
        self.set_expression(expression)

    def set_expression(self, expression):
        self.expression = expression
        if not self.female:
            folder = ROOT/"TIGER"/"dsacoustic"
            color = ["fresh","disco","electric"][expression]
            self.embed = np.fromfile(folder/f"tiger_{color}.emb", dtype="<f4").reshape(1,1,256)

    def synth(self, phones, dur, hz):
        t = sum(dur)
        target = np.broadcast_to(np.asarray(hz,np.float32),(1,t)).copy()
        # On the highest layer keep the acoustic model near its trained
        # register. The vocoder still sings the exact requested layer F0.
        f0 = np.minimum(target,523 if self.female else 466)
        zero = np.zeros_like(f0)
        steps = np.array(12,np.int64)
        lengths = np.array([dur],np.int64)
        def tokens(ids):
            return np.array([[ids[p] for p in phones]],np.int64)
        feed = dict(tokens=tokens(self.ids), durations=lengths, f0=f0, gender=zero,
                    velocity=zero+1, steps=steps)
        if self.female:
            enc = self.encoder.run(None,dict(tokens=tokens(self.varids),ph_dur=lengths))[0]
            args = dict(encoder_out=enc,ph_dur=lengths,pitch=69+12*np.log2(f0/440),
                        energy=zero,breathiness=zero,voicing=zero,tension=zero,
                        retake=np.ones((1,t,4),bool),steps=steps)
            feed["tension"] = self.variance.run(["tension_pred"],args)[0]+[0,-1.5,1.5][self.expression]
        else:
            feed.update(depth=np.array(.6,np.float32),spk_embed=np.broadcast_to(self.embed,(1,t,256)))
        mel = self.model.run(None,feed)[0]
        wave = self.vocoder.run(None,dict(mel=mel,f0=target))[0].reshape(-1)
        if not np.isfinite(wave).all() or len(wave) < t*HOP or np.max(np.abs(wave)) < .001:
            raise ValueError("Invalid DiffSinger output")
        return wave



def cuda_available():
    if not (ROOT/"gpu"/"onnxruntime").exists() or (ROOT/"cpu-only").exists():
        return False
    import ctypes as c
    try:
        # Query available local VRAM without starting nvidia-smi or a CUDA context.
        nv = c.WinDLL("nvml.dll")
        if nv.nvmlInit_v2():
            return False
        try:
            device = c.c_void_p()
            memory = (c.c_uint64*3)()
            return (not nv.nvmlDeviceGetHandleByIndex_v2(0,c.byref(device))
                    and not nv.nvmlDeviceGetMemoryInfo(device,c.byref(memory))
                    and memory[1] >= 1800*1024**2)
        finally:
            nv.nvmlShutdown()
    except (OSError,AttributeError):
        return False


@lru_cache(maxsize=1)
def runtime():
    global np
    import numpy as np
    gpu = (ROOT/"gpu"/"onnxruntime").exists() and not (ROOT/"cpu-only").exists()
    if gpu:
        sys.path.insert(0,str(ROOT/"gpu"))
    import onnxruntime as rt
    rt.disable_telemetry_events()
    return gpu


@lru_cache(maxsize=1)
def preload_cuda():
    import onnxruntime as rt
    rt.preload_dlls(directory="")


def digest(blob):
    return hashlib.sha256(blob).hexdigest()


def publish(path, blob):
    tmp = path.with_suffix(f".{os.getpid()}.part")
    try:
        tmp.write_bytes(blob)
        os.replace(tmp,path)
    finally:
        tmp.unlink(missing_ok=True)


class NewRequest(Exception):
    pass


class Renderer:
    def __init__(self):
        self.singer = None
        self.gpu = None
        self.probe_after = 0

    def voice(self, female, expression):
        # Retry CUDA when memory becomes available after a busy session.
        if self.gpu is None or (not self.gpu and time.monotonic()>self.probe_after):
            self.probe_after=time.monotonic()+15
            self.gpu=runtime() and cuda_available()
            if self.gpu:
                preload_cuda()
                self.singer=None
        if self.singer is None or self.singer.female!=female:
            self.singer = None
            self.singer = Singer(female,expression,self.gpu)
        if self.singer.expression!=expression:
            self.singer.set_expression(expression)
        return self.singer

    def layer(self, data, female, expression, hz, check):
        # Cache by pronunciation rather than position. Repeated and reordered
        # lyrics can be assembled without running either neural network again.
        unique = {}
        for _,ph,lengths,ranges in data:
            unique[tuple(ph),tuple(lengths)] = ranges
        blobs, missing = {}, []
        def unit(item):
            ph,lengths = item
            version = "sustain76" if lengths==(76,) else "word1"
            if hz>(523 if female else 466):version+="head3"
            key = digest(repr((version,female,expression,hz,ph)).encode())
            return CACHE/(key+".unit")
        for ph in unique:
            try:
                blobs[ph] = unit(ph).read_bytes()
            except FileNotFoundError:
                missing.append(ph)
        while missing:
            check()
            phones, dur, marks = ["SP"],[14],[]
            while missing and len(marks)<6:
                item = missing[0]
                ph,lengths = item
                ranges = unique[item]
                if marks and sum(dur)+sum(lengths)>400:
                    break
                missing.pop(0)
                marks.append((item,sum(dur),ranges))
                phones.extend(ph+("SP",))
                dur.extend((*lengths,16))
            try:
                model = self.voice(female,expression)
                check()
                audio = model.synth(phones,dur,hz)
            except NewRequest:
                raise
            except Exception:
                if not self.gpu:
                    raise
                # Recover on CPU if CUDA runs out of memory mid-session.
                (ROOT/"cuda-error.log").write_text(traceback.format_exc(),encoding="utf8")
                self.gpu = False
                self.probe_after=time.monotonic()+60
                self.singer = None
                model = None
                audio = self.voice(female,expression).synth(phones,dur,hz)
            for ph,start,ranges in marks:
                lo = start-3
                hi = start+ranges[-1][1]+4
                wave = audio[lo*HOP:hi*HOP].copy()
                rms = np.sqrt(np.mean(wave**2))
                wave *= min(.145/max(rms,.001), .95/max(abs(wave).max(),.001))
                blob = bytearray(struct.pack("<II",len(ranges),len(wave)))
                for j,(a,b,v,w) in enumerate(ranges):
                    blob.extend(struct.pack("<IIII",(a+3)*HOP if j else 0,
                        (b+3)*HOP if j+1<len(ranges) else len(wave),(v+3)*HOP,(w+3)*HOP))
                blob.extend(wave.astype("<f4").tobytes())
                publish(unit(ph),blob)
                blobs[ph] = blob
        return struct.pack("<I",hz)+b"".join(struct.pack("<I",idx)+blobs[tuple(ph),tuple(lengths)]
                                                for idx,ph,lengths,_ in data)

    def performance(self, raw, check, send):
        # Each pair is a MIDI note and its gate in milliseconds. Use a single
        # sequence of phonemes so the acoustic model hears both neighbours.
        header,text = raw.decode("utf8").split("\n",1)
        female,lang,expression,*notes = map(int,header[1:].split())
        lyrics = list(words(text,lang,female))
        if not lyrics or len(notes)<2*len(lyrics):
            send("done","skip")
            return
        model = self.voice(female,expression)
        phones,durations = ["SP"],[12]
        marks = []
        pitches = []
        for i,(_,ph) in enumerate(lyrics):
            midi,ms = notes[2*i:2*i+2]
            hz = 440*2**((midi-69)/12)
            frames = round(ms*44.1/HOP)
            if not lang and ph==["ax","n","d0" if female else "d"] and ms>350:
                ph[0]="ae"
            vowels = [j for j,x in enumerate(ph) if x in VOWELS or x=="oh"]
            if not vowels or frames<2*len(ph)+4 or not 95<hz<850:
                send("done","skip")
                return
            dur = [0 if j in vowels else 7 if x in ("s","sh","f","th","v","hh") else 5
                   for j,x in enumerate(ph)]
            scale = min(1.,(frames-5*len(vowels))/max(1,sum(dur)))
            dur = [max(2,round(d*scale)) if d else 0 for d in dur]
            weights = [0.35 if ph[j]=="ax" and len(vowels)>1 else 1. for j in vowels]
            for j,weight in zip(vowels,weights):
                dur[j] = max(3,round((frames-sum(dur))*weight/sum(weights)))
                weights = weights[1:]
            dur[vowels[-1]] += frames-sum(dur)
            if min(dur)<1:
                send("done","skip")
                return
            marks.append((midi,ms,sum(durations),frames))
            phones.extend(ph)
            durations.extend(dur)
            t=np.arange(frames)*HOP/44100
            # Delicate attack, settling and drift. XY still controls vibrato.
            cents=-22*np.exp(-t*27)+4*np.sin(10*t+.8*i)+2.5*np.sin(17*t+i)
            pitches.extend(hz*2**(cents/1200))
        phones.append("SP")
        durations.append(12)
        curve=np.pad(pitches,12,mode="edge")
        curve=np.convolve(np.pad(curve,2,mode="edge"),[.08,.22,.4,.22,.08],"valid")
        check()
        try:
            wave=model.synth(phones,durations,curve)
        except Exception:
            if not self.gpu:
                raise
            (ROOT/"cuda-error.log").write_text(traceback.format_exc(),encoding="utf8")
            self.gpu=False
            self.probe_after=time.monotonic()+60
            self.singer=None
            model=None
            check()
            wave=self.voice(female,expression).synth(phones,durations,curve)
        wave*=min(.14/max(.001,np.sqrt(np.mean(wave**2))),.94/max(.001,np.max(abs(wave))))
        blob=bytearray(struct.pack("<4sI",b"TAK1",len(marks)))
        for midi,ms,start,frames in marks:
            samples=wave[start*HOP:(start+frames)*HOP]
            blob.extend(struct.pack("<III",midi,ms,len(samples)))
            blob.extend(samples.astype("<f4").tobytes())
        check()
        key=phrase_key(raw)
        publish(CACHE/(key+".ads"),blob)
        send("done",key)

    def render(self, raw, check, send):
        key = phrase_key(raw)
        asset = CACHE/(key+".ads")
        if asset.exists():
            os.utime(asset,None)
            send("done",key)
            return
        options,text = raw.decode("utf8").split("\n",1)
        female,lang,expression = map(int, options.split())
        data = []
        count = 0
        tokens = re.findall(r"[a-z0-9'\u0080-\uffff]+",text.lower())
        for idx, ph in words(text, lang, female):
            if len(ph)>160:
                raise ValueError("Word too long")
            ph,lengths,ranges = score(ph)
            if HELD.fullmatch(tokens[idx].strip("'")):
                # A continuous vowel gives the time stretcher several hundred
                # milliseconds of evolving timbre without slowing normal words.
                lengths,ranges = [76],[(0,76,0,76)]
            count += len(ranges)
            if count>128 or idx>=128:
                raise ValueError("Maximum 128 syllables")
            data.append((idx,ph,lengths,ranges))
        if not data:
            raise ValueError("No lyrics")
        roots = [147,196,262,349,523] if not female else [165,220,294,392,587]
        layers = {}
        for i in [2,4,3,1,0]:
            check()
            layers[i] = self.layer(data,female,expression,roots[i],check)
            if i==2:
                preview = digest(b"center1"+raw)
                publish(CACHE/(preview+".ads"),struct.pack("<4sII",b"ADS1",len(data),1)+layers[i])
                send("preview",preview)
        publish(asset,struct.pack("<4sII",b"ADS1",len(data),5)+b"".join(layers[i] for i in range(5)))
        send("done",key)


def trim_cache():
    total = 0
    for part in CACHE.glob("*.part"):
        if time.time()-part.stat().st_mtime>86400:
            part.unlink(missing_ok=True)
    files = [p for p in CACHE.iterdir() if p.suffix in (".ads",".unit")]
    for path in sorted(files,key=lambda p:p.stat().st_mtime,reverse=True):
        total += path.stat().st_size
        if total > 512*1024**2 and time.time()-path.stat().st_mtime>60:
            path.unlink(missing_ok=True)


def serve(request):
    CACHE.mkdir(exist_ok=True)
    engine = Renderer()
    warmer = ThreadPoolExecutor(max_workers=1)
    warming = None
    idle = time.monotonic()
    inbox = request.with_suffix(".reading")
    while True:
        # Claim before opening. Windows forbids replacing a file while another
        # process has an ordinary open handle, especially during fast edits.
        try:
            os.replace(request,inbox)
        except FileNotFoundError:
            if engine.singer and time.monotonic()-idle>120:
                engine = Renderer()
            time.sleep(.006 if time.monotonic()-idle<120 else .1)
            continue
        try:
            revision,raw = inbox.read_bytes().split(b"\n",1)
        finally:
            inbox.unlink(missing_ok=True)
        def check():
            if request.exists():
                raise NewRequest
        def send(stage,key):
            check()
            target = request.with_suffix("."+revision.decode()+"."+stage)
            publish(target,key.encode("ascii"))
        try:
            # A combined request carries both the lyrics and a clip score.
            # Publish the center layer, then the native take, then spare layers.
            priority = raw.startswith(b"!")
            if priority:
                take = b"@"+raw[1:]
                header,text = raw[1:].split(b"\n",1)
                raw = b" ".join(header.split()[:3])+b"\n"+text
            def prepare_take():
                key = phrase_key(take)
                asset = CACHE/(key+".ads")
                if asset.exists():
                    os.utime(asset,None)
                    send("take",key)
                else:
                    engine.performance(take,check,lambda stage,k:send("take",k))
            def deliver(stage,key):
                send(stage,key)
                if priority and stage=="preview":
                    try:
                        prepare_take()
                    except NewRequest:
                        raise
                    except Exception:
                        (ROOT/"take-error.log").write_text(traceback.format_exc(),encoding="utf8")
                        send("take","skip")
            key = phrase_key(raw)
            asset = CACHE/(key+".ads")
            if asset.exists():
                os.utime(asset,None)
                # For cached banks the native take can follow immediately.
                send("done",key)
                if not raw.startswith(b"@") and (warming is None or warming.done()) and engine.singer is None:
                    female,lang,expression = map(int,raw.split(b"\n",1)[0].split())
                    warming = warmer.submit(engine.voice,female,expression)
            else:
                if warming is not None:
                    try:
                        warming.result()
                    except Exception:
                        engine = Renderer()
                    warming = None
                check()
                if raw.startswith(b"@"):
                    engine.performance(raw,check,send)
                else:
                    engine.render(raw,check,deliver)
        except NewRequest:
            continue
        except Exception:
            (ROOT/"render-error.log").write_text(traceback.format_exc(),encoding="utf8")
            try:
                send("done","error")
            except NewRequest:
                pass
        idle = time.monotonic()
        try:
            trim_cache()
        except OSError:
            pass


if __name__=="__main__":
    serve(Path(sys.argv[1]))

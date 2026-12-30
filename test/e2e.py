"""Teste ponta a ponta: plugin -> servidor local -> Chrome.
python3 test/e2e.py <PluginTeste> [taxa] [bloco] [segundos] [pausaA pausaB]"""
import subprocess, sys, os, time
from playwright.sync_api import sync_playwright
exe=sys.argv[1]; rate,block,secs=(sys.argv[2:5]+["48000","512","22"][len(sys.argv[2:5]):])
gap=sys.argv[5:7] or ["0","0"]; shots=os.environ.get("SHOTS")
root=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
srv=subprocess.Popen(["node",root+"/server/dev.mjs"],stdout=subprocess.DEVNULL)
time.sleep(1)
h=subprocess.Popen([exe,"http://localhost:8787",secs,rate,block,*gap,"plugin.png",os.environ.get("SOM","")],stdout=subprocess.PIPE,text=True,bufsize=1)
link=h.stdout.readline().split()[1]
MEASURE="""async()=>{const o=[];const sp=ctx.createChannelSplitter(2);source.connect(sp);const as=[0,1].map(c=>{const a=ctx.createAnalyser();a.fftSize=32768;sp.connect(a,c);return a});
await new Promise(r=>setTimeout(r,900));
for(const a of as){const f=new Float32Array(a.frequencyBinCount);a.getFloatFrequencyData(f);
let m=-999,i=0;f.forEach((v,k)=>{if(v>m){m=v;i=k}});
const hz=x=>f[Math.round(x*a.fftSize/ctx.sampleRate)];
const t=new Float32Array(2048);a.getFloatTimeDomainData(t);
o.push({hz:Math.round(i*ctx.sampleRate/a.fftSize),pico:+Math.max(...t).toFixed(3),em440:Math.round(hz(440)),em1000:Math.round(hz(1000))})}
return o}"""
try:
    with sync_playwright() as p:
        b=p.chromium.launch(args=["--autoplay-policy=no-user-gesture-required"])
        pages=[]
        for i in range(2):
            pg=b.new_page(viewport={"width":390,"height":720}); pages.append(pg)
            pg.on("pageerror",lambda e:print("ERRO JS",e)); pg.goto(link); pg.wait_for_timeout(1500); print("antes:",pg.inner_text("#status"),"|",pg.inner_text("#title"),"|",pg.inner_text("#artist")); pg.click("#play")
        t=time.time()
        for pg in pages:
            pg.wait_for_function("document.getElementById('status').textContent==='ao vivo'",timeout=15000)
        print("conectou em %.1fs"%(time.time()-t))
        for _ in range(int(float(secs))//5-1):
            time.sleep(4.1)
            if h.poll() is not None: break
            for pg in pages: print(pg.inner_text("#status"),"|",pg.inner_text(".facts").replace(chr(10)," "),"|",pg.evaluate(MEASURE) if pg.evaluate("connected") else "")
            if shots: pages[0].screenshot(path=shots)
        h.wait(timeout=30); time.sleep(10)
        print("depois do fim:",pages[0].inner_text("#status"))
        b.close()
finally:
    srv.kill(); h.kill()
print(h.stdout.read()); print("saida",h.returncode)

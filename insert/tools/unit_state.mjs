import {spawn} from "node:child_process"; import readline from "node:readline";
const D=await import("file://"+process.argv[2]);
const p=spawn(process.env.MIDI_BRIDGE||"./midi_state",{stdio:["pipe","pipe","inherit"]}); p.on("exit",c=>{if(c)process.exit(c)});
const q=new D.MessageQueue({now:()=>performance.now(),setTimer:(f,m)=>setTimeout(f,m),clearTimer:h=>clearTimeout(h)});
readline.createInterface({input:p.stdout}).on("line",l=>q.push([...Buffer.from(l,"hex")]));
const ok=new Set([0x20,0x21,0x22,0x29]); let c;
const io={send(b){if(!ok.has(b[4]))throw new Error("read only");p.stdin.write(Buffer.from(b).toString("hex")+"\n")},next:m=>q.next(m),now:()=>performance.now(),sleep:m=>new Promise(r=>setTimeout(r,m)),stopped:()=>false,release(){},letGo(){}};
c=new D.DoorClient(io,{onFault:f=>console.log("fault:",f.text)}); await io.sleep(600);
await c.sayHello(); const h=c.hello; console.log(JSON.stringify(h,(k,v)=>v instanceof Uint8Array?D.digestHex(v):v).slice(0,900));
const l=await c.listPacks(0,false,c.canHeader()); console.log(l.entries.length,"files"); for(const e of l.entries) if(/insert|probe|base|8 tracks|recstart|tune/.test(e.name)) {const x=await c.hashPack(e.name); console.log(e.name,e.size,"v"+e.version,typeof x.sha256==="string"?x.sha256:D.digestHex(x.sha256));}
p.kill();process.exit(0);

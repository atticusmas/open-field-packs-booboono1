import {spawn} from "node:child_process"; import {writeFileSync} from "node:fs"; import readline from "node:readline";
const D=await import("file://"+process.argv[2]); const dir=process.argv[3];
const p=spawn(process.env.MIDI_BRIDGE||"./midi_read",{stdio:["pipe","pipe","inherit"]}); let gone=false; p.on("exit",c=>{gone=true;if(c)process.exit(c)});
const clock={now:()=>performance.now(),setTimer:(f,m)=>setTimeout(f,m),clearTimer:h=>clearTimeout(h)};
const q=new D.MessageQueue(clock);
readline.createInterface({input:p.stdout}).on("line",l=>q.push([...Buffer.from(l,"hex")]));
let c; const ok=new Set([0x20,0x29,0x2B,0x2C]);
const io={send(b){if(!ok.has(b[4]))throw new Error("only reading commands");if(gone)throw new Error("gone");p.stdin.write(Buffer.from(b).toString("hex")+"\n")},next:m=>q.next(m),now:()=>performance.now(),sleep:m=>new Promise(r=>setTimeout(r,m)),stopped:()=>false,release(){},letGo(){}};
c=new D.DoorClient(io,{onFault:f=>console.log("fault:",f.text)});
await io.sleep(700);
const r=await c.sayHello(); const h=c.hello; console.log("hello base",h.baseVersion,h.release,"door build",h.build,"fw",D.firmwareOf(h.osId));
const {existsSync,readFileSync}=await import("node:fs"); const snap="seen.json"; const seen=existsSync(snap)?JSON.parse(readFileSync(snap)):{};
const L=await c.listLogs(); const now=Object.fromEntries(L.entries.map(e=>[e.name,e.size]));
const L2=(await io.sleep(9000), await c.listLogs()); const grow=L2.entries.filter(e=>now[e.name]!==e.size).map(e=>e.name);
const todo=L2.entries.filter(e=>seen[e.name]!==e.size); console.log("files",L2.entries.length,"new or grown since last read:",todo.map(e=>e.name).join(" ")||"none"); console.log("growing now (the current log):",grow.join(" ")||"none seen in 9 s");
for(const e of todo){const f=await c.readLog(e.name);writeFileSync(dir+"/"+f.name,f.data);console.log("got",f.name,f.size,f.cut?"CUT":"");seen[e.name]=e.size;writeFileSync(snap,JSON.stringify(seen));}
p.kill();process.exit(0);

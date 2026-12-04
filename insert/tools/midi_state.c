// stdin: hex SysEx per line -> OP-1; OP-1 SysEx -> stdout hex. Only door hello/status/logs/logread pass.
#include <CoreMIDI/CoreMIDI.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <string.h>
#include <pthread.h>
static MIDIPortRef out; static MIDIEndpointRef dst; static unsigned char sx[1<<17]; static int n=0;
static void rd(const MIDIPacketList*l,void*a,void*b){const MIDIPacket*p=l->packet;for(UInt32 i=0;i<l->numPackets;i++){for(int k=0;k<p->length;k++){unsigned char x=p->data[k];if(x>=0xf8)continue;if(x==0xf0)n=0,sx[n++]=x;else if(n){if(x>=0x80&&x!=0xf7){n=0;continue;}if(n<(int)sizeof sx)sx[n++]=x;if(x==0xf7){for(int j=0;j<n;j++)printf("%02x",sx[j]);printf("\n");fflush(stdout);n=0;}}}p=MIDIPacketNext(p);}}
static int isop(MIDIEndpointRef e,char*c){CFStringRef s=0;MIDIObjectGetStringProperty(e,kMIDIPropertyDisplayName,&s);c[0]=0;if(s){CFStringGetCString(s,c,200,kCFStringEncodingUTF8);CFRelease(s);}return strcasestr(c,"op-1")!=0;}
static void*in(void*x){static char l[1<<16];static unsigned char m[1<<15],pb[1<<16];while(fgets(l,sizeof l,stdin)){int k=0;unsigned v;for(char*p=l;sscanf(p,"%2x",&v)==1;p+=2)m[k++]=v;
 if(k<7||m[0]!=0xf0||m[1]!=0x7d||m[2]!=0x4f||m[3]!=0x46||!(m[4]==0x20||m[4]==0x29||m[4]==0x21||m[4]==0x22)){fprintf(stderr,"REFUSED\n");continue;}
 MIDIPacketList*pl=(MIDIPacketList*)pb;MIDIPacket*q=MIDIPacketListInit(pl);q=MIDIPacketListAdd(pl,sizeof pb,q,0,k,m);if(q)MIDISend(out,dst,pl);}
 _Exit(0);}
int main(){MIDIClientRef c;MIDIPortRef ip;char nm[200];MIDIClientCreate(CFSTR("oplog"),0,0,&c);MIDIInputPortCreate(c,CFSTR("i"),rd,0,&ip);MIDIOutputPortCreate(c,CFSTR("o"),&out);int f=0,g=0;
 for(ItemCount i=0;i<MIDIGetNumberOfSources();i++){MIDIEndpointRef e=MIDIGetSource(i);if(isop(e,nm)){fprintf(stderr,"source %s\n",nm);if(!f++)MIDIPortConnectSource(ip,e,0);}}
 for(ItemCount i=0;i<MIDIGetNumberOfDestinations();i++){MIDIEndpointRef e=MIDIGetDestination(i);if(isop(e,nm)){fprintf(stderr,"dest %s\n",nm);if(!g++)dst=e;}}
 if(f!=1||g!=1){fprintf(stderr,"need exactly one port: %d/%d\n",f,g);return 3;}
 pthread_t t;pthread_create(&t,0,in,0);CFRunLoopRun();}

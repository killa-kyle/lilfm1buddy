/* SPDX-License-Identifier: MPL-2.0
 * RAM-only FM-1 controller. No install, file or firmware commands. */
static void stage_draw(uint32_t state) {
  const char* engines[]={"FM","ORGAN","FILTER"};
  const char* names[]={"GLASS","WIRE","CHIME","REED","PIPE","GOSPEL","SAW","PULSE","TRIANGLE"};
  uint32_t bank=state&15,mode=state>>4;
  for(int y=0;y<240;y+=40){
    scr_begin(0,y,240,40,RGB(8,14,25));
    scr_text(12,10,&FONT_S,"BUDDY    /    LIVE",RGB(78,233,210),215);
    scr_bold(12,42,&FONT_L,bank<9?engines[bank/3]:"LINKING",0xffff,218);
    scr_bold(12,82,&FONT_L,bank<9?names[bank]:"ESP32",RGB(255,189,75),218);
    scr_text(12,127,&FONT_S,mode==2?"RECORDING":mode==1?"PLAYING":"STOPPED",mode==2?RGB(255,75,75):0xffff,214);
    scr_text(12,165,&FONT_S,"SEL  ENGINE   K1  PATCH",0xffff,218);
    scr_text(12,190,&FONT_S,"PLAY / REC     OCT - +",0xffff,218);
    scr_text(12,214,&FONT_S,"REBOOT TO EXIT",RGB(78,233,210),218);
    scr_blit();
  }
}
static void stage_loop(void){
 uint32_t last=~0u, sent=0,shown=15,sequence=0,octave=3;
 stage_draw(shown);
 for(;;){
  uint32_t now=ldr_ms(),n;
  const uint8_t* p;
  ldr_poll();usb_retry(now);
  if(ota_frame_get(&p,&n)){
    if(n==5 && p[0]==0x7d && p[1]=='L' && p[2]=='S' && p[3]<9 && p[4]<3){
     uint32_t state=p[3]+16u*p[4];
     if(shown!=state){shown=state;stage_draw(state);}
    }
    ota_frame_done();
  }
  fm1_input_scan();
  int32_t sel=fm1_enc_take(0),knob=fm1_enc_take(2)+fm1_enc_take(6);
  uint32_t b=fm1_input_edges(0),keys=fm1_in.notes;
  if((b&1)&&octave>0)octave--;
  if((b&2)&&octave<6)octave++;
  if(usb.config && (last!=keys || now-sent>=120 || sel || knob || b)){
   uint8_t frame[]={0xf0,0x7d,'L','S',sequence++&127,keys&127,(keys>>7)&127,(keys>>14)&127,(keys>>21)&127,
   octave,sel>0?2:sel<0?1:0,knob>0?2:knob<0?1:0,(b>>12)&3,0xf7};
   pk_wire(frame,sizeof frame);sent=now;last=keys;
  }
 }
}

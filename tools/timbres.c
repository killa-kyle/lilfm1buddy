// Generate DUBWISE's harmonic tables with its own code on the build host.
// Copy the bit patterns at startup instead of computing the Fourier series on the S3.
#include <stdio.h>
#include "dub/app/engine/voices.c"
static void emit(const char *name,const void *data,size_t n){
 const unsigned char *bytes=data;
 printf("static const unsigned char data_%s[]={",name);
 for(size_t i=0;i<n;i++)printf("%u,",bytes[i]);
 printf("};\nmemcpy(%s,data_%s,sizeof %s);\n",name,name,name);
}
int main(void){
 reed_tables(); horn_tables();
 puts("#include <string.h>\nstatic void load_timbres(void){");
 emit("reed_tab",reed_tab,sizeof reed_tab);
 emit("horn_tab",horn_tab,sizeof horn_tab);
 emit("horn_rms",horn_rms,sizeof horn_rms);
 puts("}");
 return 0;
}

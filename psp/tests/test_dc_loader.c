/* Run on a host from psp/ with a valid converted pack. All mutations
   happen in an isolated copy, never in the installed game or source ZIP. */
#define _POSIX_C_SOURCE 200809L
#include "levels.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void standalone(const char *file){
    assert(!dlc_load(file));
    assert(!levels_select(1));
    assert(!strcmp(stage_at(1)->title,"Small Fish Small Pond"));
    assert(stage_at(40)&&!stage_at(41));
}
int main(int argc,char **argv){
    assert(argc==2 && levels_load("dist/FeedingFrenzy/levels.bin"));
    char name[]="/tmp/ffdc-test-XXXXXX";
    int fd=mkstemp(name);
    assert(fd>=0 && !close(fd));
    standalone(name);
    FILE *src=fopen(argv[1],"rb");
    assert(src && !fseek(src,0,SEEK_END));
    long bytes=ftell(src);rewind(src);
    assert(bytes>2000000 && bytes<30000000);
    unsigned char *data=malloc(bytes);
    assert(data && fread(data,bytes,1,src)==1 && !fclose(src));
    const long offsets[]={0,12,37,128,184204,bytes-1};
    for(unsigned i=0;i<sizeof offsets/sizeof *offsets;i++){
        data[offsets[i]]^=1;
        FILE *f=fopen(name,"wb");
        assert(f && fwrite(data,bytes,1,f)==1 && !fclose(f));
        standalone(name);
        data[offsets[i]]^=1;
    }
    FILE *f=fopen(name,"wb");
    assert(f && fwrite(data,bytes-1,1,f)==1 && !fclose(f));
    standalone(name);
    f=fopen(name,"wb");
    assert(f && fwrite(data,bytes,1,f)==1 && fputc(0,f)!=EOF && !fclose(f));
    standalone(name);
    assert(dlc_load(argv[1]) && levels_select(1));
    assert(stage_at(80) && !strcmp(stage_at(80)->title,"Final Match"));
    assert(!unlink(name));
    standalone(name);
    free(data);
    puts("PASS: absent, empty, corrupt header, stage or texture, truncation, trailing bytes and base fallback");
}

// tools/shader.c: a PC shader of the zones (build/shaders/*.bin, FFCONV_SHADERDUMP=dir build/account zone.ff) as readable GLSL.
// cc -O1 -o build/shader ... (see below); build/shader file.bin
#include <stdio.h>
#include <stdlib.h>
#include "mojoshader.h"
int main(int n, char **a) {
    for (int k = 1; k < n; k++) {
        FILE *f = fopen(a[k], "rb"); if (!f) { perror(a[k]); return 1; } fseek(f, 0, SEEK_END); long s = ftell(f); rewind(f); unsigned char *b = malloc(s); fread(b, 1, s, f); fclose(f);
        const MOJOSHADER_parseData *p = MOJOSHADER_parse("glsles3", "main", b, s, 0, 0, 0, 0, 0, 0, 0); printf("// %s\n", a[k]);
        for (int i = 0; i < p->error_count; i++) printf("// error %s\n", p->errors[i].error);
        for (int i = 0; i < p->symbol_count; i++) printf("// %s %s%d x%d\n", p->symbols[i].name, p->symbols[i].register_set == 3 ? "s" : "c", p->symbols[i].register_index, p->symbols[i].register_count);
        for (int i = 0; i < p->constant_count; i++) printf("// const c%d = %g %g %g %g\n", p->constants[i].index, p->constants[i].value.f[0], p->constants[i].value.f[1], p->constants[i].value.f[2], p->constants[i].value.f[3]);
        puts(p->output ? p->output : "// nothing");
    }
}

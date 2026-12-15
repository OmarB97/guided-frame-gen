/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 OmarB97 */
/* Build with the ten-patch helper's payload/include on the include path. */
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "cheats_daily.h"
static int want(const char *body,const char *name,int max,int alive,int fresh){
    long long value=0;
    int has=cd_beat_field(body,name,&value);
    return cd_value_want(1,1,fresh,alive,has,value,max);
}
int main(void){
    char b[96];
    for(int g=0;g<7;++g)for(int p=0;p<21;++p)for(int a=0;a<2;++a)for(int f=0;f<2;++f){
        snprintf(b,sizeof b,"{\"pieces\":%d,\"group\":%d,\"alive\":%d}",p,g,a);
        assert(want(b,"pieces",18,a,f)==(a&&f&&p<=18?p:0));
        assert(want(b,"group",4,a,f)==(a&&f&&g<=4?g:0));
    }
    assert(!want("{\"pieces\":12}","group",4,1,1));
    assert(!want("{\"group\":\"4\"}","group",4,1,1));
    assert(!cd_value_may_write(1,0));
    puts("PASS 588 combinations of helper field decoding, age and permission, plus missing group and version lock");
}

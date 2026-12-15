/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 OmarB97 */
/* Exercise the real per-frame entry, setup, pass tables and callbacks with the published mock game. */
#define main original_test
#include "host_test.c"
#undef main

static PCase *start30(void){
    PCase *c=pbegin();
    c->rate=GFG_RATE;c->f.cadence=33333;c->f.group_request=GFG_GROUP;c->f.pieces_request=12;
    return c;
}

int main(void){
    uint8_t record[128];memset(record,0xa5,sizeof record);
    M40Dynamic output={0};
    put32(record+8,GFG_60?13:3);assert(!output120_result(&output,record,0,10,20));
    put32(record+8,GFG_60?3:13);assert(output120_result(&output,record,0,10,20));
    PCase *c=start30();MdState*s=c->s;
    assert(s->profile.out_w==GFG_WIDTH&&s->profile.out_h==GFG_HEIGHT);
    assert(s->profile.grid_w==960&&s->profile.grid_h==540);
    assert(s->profile.image_bytes==(GFG_GROUP==4?15728640:9437184));
    for(unsigned k=0;k<5;++k)if(k!=GFG_GROUP){
        c->f.group_request=(uint8_t)k;pcall(c,0,sizeof commands,0);assert(!register_calls);
    }
    c->f.group_request=GFG_GROUP;c->f.cadence=25000;pcall(c,0,sizeof commands,0);
    c->f.cadence=33333;c->rate=3;pcall(c,0,sizeof commands,0);
    c->rate=GFG_RATE;c->f.hdr_format=0x1c;pcall(c,0,sizeof commands,0);
    c->f.hdr_format=0x18;c->f.hz120=0;pcall(c,0,sizeof commands,0);assert(!register_calls);
    c->f.hz120=1;pwarm(c);
    assert(registered_count==(GFG_60?4:6)&&c->rate==1);
    const uint8_t words[]={7,8,9,10,11,12,13,14,15,16,17,18};
    for(unsigned j=0;j<320;++j){
        unsigned g=s->d.groups,page=g%M40_TABLES,bank=page%2,shown=M40_OURS_INDEX(page);
        c->f.pieces_request=words[j%sizeof words];wire_count=0;
        pcall(c,j&1,sizeof commands,shown);
        assert(s->d.groups==g+1&&wire_count==GFG_RATE-1&&wire_index[0]==3+2*bank);
        if(!GFG_60)assert(wire_index[1]==2+2*bank&&wire_index[2]==shown);
        assert(safe_index==shown&&safe_calls==j+1);
        const uint8_t*t=(const uint8_t*)s->d.runtime->setup.table.va+page*M40_PAGE_BYTES;
        uint32_t a=word(t+0x910),b=word(t+0x914),z=word(t+0x918);
        assert(field(a,b,z,8,4)==5&&field(a,b,z,84,2)==(GFG_60?1:3));
        assert(field(a,b,z,86,2)==(GFG_GROUP==4?2:0)&&crc8(a,b,z)==(z&255));
        assert(field(a,b,z,72,8)==(s->d.frames&255));
        assert(word(t+0x224)==(c->f.pieces_request<9?3:c->f.pieces_request<11?15:((c->f.pieces_request+1)&2)?31:63));
        if(GFG_60)assert(word(t+0xa44)==3&&word(t+0xa28)==s->profile.out_desc[2]&&word(t+0xa68)==s->profile.out_desc[2]);
        printf("wire %u %u %08x %08x %08x %u %u %u %u %u\n",GFG_GROUP,j,a,b,z,wire_count,wire_index[0],wire_index[1],wire_index[2],shown);
    }
    wire_count=0;c->f.group_request=0;
    for(int i=0;i<4;++i)pcall(c,0,sizeof commands,0);
    assert(!wire_count&&c->rate==GFG_RATE);
    c->f.group_request=GFG_GROUP;c->f.pieces_request=0;pcall(c,0,sizeof commands,0);
    c->f.pieces_request=19;pcall(c,0,sizeof commands,0);
    c->f.pieces_request=12;pcall(c,0,sizeof commands,0);pcall(c,1,sizeof commands,1);
    assert(!wire_count);
    pcall(c,0,sizeof commands,M40_OURS_INDEX(s->d.groups%M40_TABLES));assert(wire_count==GFG_RATE-1);
    wire_count=0;safe_refuse=1;pcall(c,0,sizeof commands,0);assert(!wire_count);
    pcall(c,0,16,0);assert(!wire_count&&s->d.room_skips);
    assert(c->rate==GFG_RATE);
    for(int i=0;i<32;++i)pcall(c,0,sizeof commands,0);
    qset(1,(unsigned[][2]){{12,0}});pcall(c,0,sizeof commands,0);assert(!wire_count&&s->d.brake_skips);
    assert(c->rate==GFG_RATE);
    qset(0,NULL);
    for(int i=0;i<32;++i)pcall(c,0,sizeof commands,0);
    reject_slot=1;pcall(c,0,sizeof commands,0);assert(s->d.refusals==1&&!wire_count);
    if(!GFG_60){
        s->d.slow_hold=0;reject_slot=2;pcall(c,0,sizeof commands,2+2*(s->d.groups%2));assert(wire_count==1);
        s->d.slow_hold=0;reject_slot=3;wire_count=0;pcall(c,0,sizeof commands,M40_OURS_INDEX(s->d.groups%M40_TABLES));assert(wire_count==2);
    }
    /* A bad game surface must never leave the game at the one-refresh interval. */
    c->f.screen_w=1920;
    for(int i=0;i<8;++i)pcall(c,0,sizeof commands,0);
    assert(c->rate==GFG_RATE);
    pend(c);
    puts("30 fps: 320 groups, CRC, HUD, queue and format refusal, watchdog loss and recovery PASS (host mocks)");
}

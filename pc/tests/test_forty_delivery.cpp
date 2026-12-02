/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SPDX-FileCopyrightText: Copyright 2026 quietsilicon */
#include <cassert>
#include <cstdio>
#include "veyra/pipeline/ExtGuide40Delivery.h"
using namespace veyra::extguide;
static std::shared_ptr<Guidance> base(){auto g=std::make_shared<Guidance>();g->baseWords=std::make_shared<const std::vector<uint32_t>>(4,0x1234);return g;}
static std::shared_ptr<Guidance> detail(std::shared_ptr<Guidance> b,unsigned frame){auto g=std::make_shared<Guidance>(*b);auto d=std::make_shared<SecondSlotFrame>();d->baseWords=b->baseWords;d->info.sourceFrame=frame;g->secondSlot=d;return g;}
int main(){
    FortyDelivery q;auto a=base(),b=base(),c=base();
    auto feed=[&](uint64_t slot,uint8_t part,uint8_t count,bool like=false,bool repeat=false,std::shared_ptr<const Guidance> bg={},std::shared_ptr<const Guidance> dg={},DetailResult r=DetailResult::Damaged){return q.ingest(slot,part,count,like,repeat,bg,dg,r);};
    assert(feed(0,0,0).passCurrent);assert(!q.holding());
    assert(!feed(1,1,1,false,false,a).passCurrent);feed(2,2,1,false,false,{},detail(a,1),DetailResult::Accepted);
    auto d=feed(3,0,0);assert(d.holdCurrent&&!d.publishHeld&&q.holding());
    feed(4,1,2,false,false,b);d=feed(5,2,2,false,false,{},detail(b,2),DetailResult::Accepted);
    assert(d.publishHeld&&d.detail&&d.why==Fallback::None&&d.guidance->secondSlot->info.sourceFrame==2&&!q.holding());
    assert(!feed(6,2,2,false,false,{},{},DetailResult::Repeat).publishHeld); // repeated HDMI detail never republishes pixels
    assert(feed(7,0,0).holdCurrent);feed(8,1,3,false,false,c);
    d=feed(9,2,3,false,false,{},{},DetailResult::Oversize);
    assert(d.publishHeld&&!d.detail&&d.guidance==c&&d.why==Fallback::Oversize); // oversized detail falls back to SAME base
    assert(feed(10,0,0).holdCurrent);assert(!feed(11,0,0,false,true).publishHeld);
    // Base and detail of one group name different frames: neither is known
    // to be this picture's. It is released at once with nothing attached: it
    // does not wait for the next picture and never carries another frame's base.
    feed(12,1,4,false,false,a);d=feed(13,2,5,false,false,{},{},DetailResult::Counter);
    assert(d.publishHeld&&!d.detail&&!d.guidance&&d.why==Fallback::Counter&&!q.holding());
    d=feed(14,0,0);assert(!d.publishHeld&&d.holdCurrent&&q.holding());
    feed(15,1,5,false,false,b);d=feed(16,2,5,false,false,{},detail(a,5));
    assert(d.publishHeld&&!d.detail&&d.guidance==b&&d.why==Fallback::Damaged); // same counter, WRONG base object rejected
    feed(17,0,0);feed(18,1,6,false,false,c);
    d=feed(23,0,0,true);assert(d.publishHeld&&d.guidance==c&&d.why==Fallback::Missing&&!q.holding());
    feed(24,0,0);d=feed(60,0,0);assert(d.discardHeld&&d.passCurrent&&!q.holding());
    feed(61,1,8,false,false,a);feed(62,0,0);d=feed(0,0,0);assert(d.discardHeld&&d.passCurrent);
    // A whole detail made from other base content: the base is not this
    // picture's either, although its counter matches.
    q.reset();feed(1,1,0);feed(2,2,0);feed(3,0,0);feed(4,1,7,false,false,a);
    d=feed(5,2,7,false,false,{},{},DetailResult::Fingerprint);
    assert(d.publishHeld&&!d.detail&&!d.guidance&&d.why==Fallback::Fingerprint&&!q.holding());
    // Every other detail failure leaves the same-picture base in use.
    for(auto [r,why]:{std::pair{DetailResult::Damaged,Fallback::Damaged},{DetailResult::Frame,Fallback::Frame},{DetailResult::Adjacency,Fallback::Adjacency},{DetailResult::NotReady,Fallback::Damaged}}){
        q.reset();feed(1,1,0);feed(2,2,0);feed(3,0,0);feed(4,1,9,false,false,b);
        d=feed(5,2,9,false,false,{},{},r);assert(d.publishHeld&&!d.detail&&d.guidance==b&&d.why==why);
    }
    // No detail before the next picture: the base serves, named "missing".
    q.reset();feed(1,1,0);feed(2,2,0);feed(3,0,0);feed(4,1,9,false,false,c);
    d=feed(5,0,0);assert(d.publishHeld&&d.guidance==c&&d.why==Fallback::Missing&&d.holdCurrent);
    // Neither base nor detail: released by the next picture with nothing.
    d=feed(6,0,0);assert(d.publishHeld&&!d.guidance&&d.why==Fallback::NoBase&&d.holdCurrent);
    // A detail straight after the picture: the base was lost or its header
    // unreadable (a tear through the header row). Released at once, not at
    // the next picture.
    d=feed(7,2,10,false,false,{},{},DetailResult::NoBase);
    assert(d.publishHeld&&!d.guidance&&d.why==Fallback::NoBase&&!q.holding());
    assert(feed(8,0,0).holdCurrent);
    // An unreadable base (dimmed, level table not ready) and its detail.
    feed(9,1,10);d=feed(10,2,10,false,false,{},{},DetailResult::NotReady);
    assert(d.publishHeld&&!d.guidance&&d.why==Fallback::NoBase);
    // A stale base in every second group, as captured live: each picture is
    // released two slots after it arrived, never three, never with the
    // other frame's base.
    q.reset();feed(1,1,0);feed(2,2,0);uint64_t slot=3;
    for(unsigned frame=10;frame<60;++frame){
        const bool stale=frame%2==1;auto bg=base();
        d=feed(slot,0,0);assert(d.holdCurrent&&!d.publishHeld);const uint64_t arrived=slot++;
        feed(slot++,1,uint8_t(stale?frame-2:frame),false,false,bg);
        d=feed(slot,2,uint8_t(frame),false,false,{},stale?nullptr:detail(bg,frame),stale?DetailResult::Counter:DetailResult::Accepted);
        assert(d.publishHeld&&slot-arrived==2&&!q.holding());++slot;
        if(stale)assert(!d.guidance&&d.why==Fallback::Counter);else assert(d.detail&&d.guidance->secondSlot->info.sourceFrame==frame);
    }
    // Order base, detail, picture (the base header's lead field says 1): the pair belongs to the picture after it,
    // which passes at once with the pair attached. No picture is held.
    {FortyDelivery f;const auto in=[&](uint64_t slot,uint8_t part,uint8_t count,bool like=false,bool repeat=false,std::shared_ptr<const Guidance> bg={},std::shared_ptr<const Guidance> dg={},DetailResult r=DetailResult::Damaged){
            return f.ingest(slot,part,count,like,repeat,bg,dg,r,part==1?kLeadDataFirst:uint8_t(0));};
        uint64_t s=10;
        for(unsigned frame=1;frame<=120;++frame){
            auto bg=base();const unsigned kind=frame%8;   // 0 good ... 3 counter, 4 fingerprint, 5 oversize, 6 detail missing, 7 late game frame
            auto x=in(s++,1,uint8_t(kind==3?frame-2:frame),false,false,bg);assert(!x.passCurrent&&!x.holdCurrent&&!x.publishHeld&&!f.holding());
            if(kind!=6){x=in(s++,2,uint8_t(frame),false,false,{},kind==3||kind==4||kind==5?nullptr:detail(bg,frame),
                kind==3?DetailResult::Counter:kind==4?DetailResult::Fingerprint:kind==5?DetailResult::Oversize:DetailResult::Accepted);
                assert(!x.passCurrent&&!x.publishHeld&&!f.holding());}
            x=in(s++,0,0);assert(x.passCurrent&&x.attachCurrent&&!x.holdCurrent&&!x.publishHeld&&!f.holding());
            if(kind==3)assert(!x.guidance&&x.why==Fallback::Counter);
            else if(kind==4)assert(!x.guidance&&x.why==Fallback::Fingerprint);
            else if(kind==5)assert(!x.detail&&x.guidance==bg&&x.why==Fallback::Oversize);
            else if(kind==6)assert(!x.detail&&x.guidance==bg&&x.why==Fallback::Missing);
            else assert(x.detail&&x.why==Fallback::None&&x.guidance->secondSlot->info.sourceFrame==frame&&x.guidance->secondSlot->baseWords==bg->baseWords);
            if(kind==7){x=in(s++,0,0,false,true);assert(x.dropCurrent&&!x.passCurrent&&!x.attachCurrent);       // the game was late: the same picture again
                x=in(s++,0,0,false,true);assert(x.dropCurrent);}
        }
        // A picture with nothing on the refresh before it, and one after covered data: passes with nothing.
        auto x=in(s++,0,0);assert(x.passCurrent&&x.attachCurrent&&!x.guidance&&x.why==Fallback::NoBase);
        auto bg=base();in(s++,1,200,false,false,bg);in(s++,2,200,false,false,{},detail(bg,200),DetailResult::Accepted);in(s++,0,0,true);
        x=in(s++,0,0);assert(x.passCurrent&&!x.guidance&&x.why==Fallback::NoBase);                             // the pair was not on the refresh before it
        // A new picture that is not a repeat always passes, even when flagged like the one before a pair.
        bg=base();in(s++,1,201,false,false,bg);in(s++,2,201,false,false,{},detail(bg,201),DetailResult::Accepted);
        x=in(s++,0,0,false,true);assert(x.passCurrent&&x.detail);                                              // "repeat" of a picture from before the pair is this pair's picture
        // The console shows the detail picture for a second refresh (the game's own picture came a refresh late): the
        // picture after it still takes the pair, after one repeat or after two.
        for(unsigned extra=1;extra<=2;++extra){
            bg=base();const uint8_t n=uint8_t(210+extra);auto dg=detail(bg,n);in(s++,1,n,false,false,bg);in(s++,2,n,false,false,{},dg,DetailResult::Accepted);
            for(unsigned i=0;i<extra;++i){x=in(s++,2,n,false,false,{},dg,DetailResult::Repeat);assert(!x.passCurrent&&!x.attachCurrent&&!x.publishHeld&&!f.holding());}
            x=in(s++,0,0);assert(x.passCurrent&&x.attachCurrent&&x.detail&&x.why==Fallback::None&&x.guidance==dg);
        }
        // A refused pair shown twice keeps its reason and still carries nothing; an oversized one keeps its base.
        bg=base();in(s++,1,220,false,false,bg);in(s++,2,220,false,false,{},{},DetailResult::Fingerprint);in(s++,2,220,false,false,{},{},DetailResult::NoBase);
        x=in(s++,0,0);assert(x.passCurrent&&!x.guidance&&x.why==Fallback::Fingerprint);
        bg=base();in(s++,1,221,false,false,bg);in(s++,2,221,false,false,{},{},DetailResult::Oversize);in(s++,2,221,false,false,{},{},DetailResult::NoBase);
        x=in(s++,0,0);assert(x.passCurrent&&!x.detail&&x.guidance==bg&&x.why==Fallback::Oversize);
        // Not the same detail again: another counter, a sample in between, or a sample the reader does not call a
        // repeat. Nothing is carried over.
        {bg=base();auto dg=detail(bg,222);in(s++,1,222,false,false,bg);in(s++,2,222,false,false,{},dg,DetailResult::Accepted);in(s++,2,223,false,false,{},dg,DetailResult::Repeat);
        x=in(s++,0,0);assert(x.passCurrent&&!x.guidance&&x.why==Fallback::NoBase);
        bg=base();dg=detail(bg,224);in(s++,1,224,false,false,bg);in(s++,2,224,false,false,{},dg,DetailResult::Accepted);in(s++,0,0,true);in(s++,2,224,false,false,{},dg,DetailResult::Repeat);
        x=in(s++,0,0);assert(x.passCurrent&&!x.guidance&&x.why==Fallback::NoBase);
        bg=base();dg=detail(bg,225);in(s++,1,225,false,false,bg);in(s++,2,225,false,false,{},dg,DetailResult::Accepted);in(s++,2,225,false,false,{},{},DetailResult::Damaged);
        x=in(s++,0,0);assert(x.passCurrent&&!x.guidance&&x.why==Fallback::NoBase);}
        // The console switches order while the app runs (another build started): each order is followed from its first base.
        FortyDelivery g;auto b1=base(),b2=base();
        g.ingest(1,1,1,false,false,b1,{},DetailResult::Damaged,2);g.ingest(2,2,1,false,false,{},detail(b1,1),DetailResult::Accepted);
        auto y=g.ingest(3,0,0,false,false,{},{});assert(y.holdCurrent&&g.holding()&&!g.dataFirst());           // picture, base, detail
        y=g.ingest(4,1,2,false,false,b2,{},DetailResult::Damaged,kLeadDataFirst);assert(y.publishHeld&&!y.guidance&&!g.holding()&&g.dataFirst());
        g.ingest(5,2,2,false,false,{},detail(b2,2),DetailResult::Accepted);
        y=g.ingest(6,0,0,false,false,{},{});assert(y.passCurrent&&y.attachCurrent&&y.detail&&!g.holding());
        auto b3=base();y=g.ingest(7,1,3,false,false,b3,{},DetailResult::Damaged,2);assert(!g.dataFirst()&&!y.publishHeld);
        g.ingest(8,2,3,false,false,{},detail(b3,3),DetailResult::Accepted);
        y=g.ingest(9,0,0,false,false,{},{});assert(y.holdCurrent&&g.holding());
    }
    // Variable gaps/repeated data with one explicit pixel token and original
    // timestamp per real picture: neither future guidance nor wrong timestamps.
    q.reset();feed(1,1,0);feed(2,2,0);unsigned heldToken=0,published=0;uint64_t originalPts=0;
    slot=3;
    for(unsigned frame=1;frame<=200;++frame){
        d=feed(slot,0,0);assert(d.holdCurrent&&!d.publishHeld);heldToken=frame;originalPts=slot*83333;slot++;
        auto bg=base();feed(slot++,1,uint8_t(frame),false,false,bg);
        d=feed(slot++,2,uint8_t(frame),false,false,{},frame%5?detail(bg,frame):nullptr,frame%5?DetailResult::Accepted:DetailResult::Oversize);
        assert(d.publishHeld&&heldToken==frame&&originalPts==(slot-3)*83333);
        if(d.detail)assert(d.guidance->secondSlot->info.sourceFrame==heldToken);else assert(d.guidance==bg&&d.why==Fallback::Oversize);
        ++published;for(unsigned repeat=0;repeat<frame%3;++repeat)assert(!feed(slot++,2,uint8_t(frame),false,false,{},{},DetailResult::Repeat).publishHeld);
    }
    assert(published==200&&!q.holding());
    std::puts("PASS: same-picture delivery, immutable base binding, named reason for every picture without detail, no base from another frame, on-time release, the data-first order with no hold, repeats, gaps, timeout, reset and original timestamps");
}

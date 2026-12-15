// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: Copyright 2026 OmarB97
// Build only with mock_helper first on the include path. No network or device access.
#include "veyra/pipeline/ExtGuideHeartbeat.h"
#include <fstream>
#include <iostream>
using namespace veyra::extguide;
int main(int argc,char** argv){
    assert(argc==5);expectedGroup=std::stoi(argv[3]);std::string dir(argv[1]);std::ifstream list(argv[2]);assert(list);
    listReply=std::string(std::istreambuf_iterator<char>(list),{});
    std::string file=argv[4];
    const auto cfg=Settings::load(std::wstring(file.begin(),file.end()));
    assert(cfg.enable&&cfg.capturegroup==expectedGroup&&cfg.pieces==4&&cfg.packed());
    assert(cfg.refreshes==(expectedGroup==1?3:expectedGroup==2?4:2));
    assert(cfg.piecesform==(expectedGroup<=2?2:1));
    for(int g=1;g<=4;++g)assert(groupFile(listReply,g)==(g==expectedGroup));
    auto& guard=captureGroup();guard.open(expectedGroup,false);
    piecesStageFlag()=true;piecesTwoFlag()=true;piecesWish()=4;piecesForm()=1;
    using P=CaptureGroup::Phase;using S=CaptureGroup::Sample;
    const int64_t start=groupClock();
    Heartbeat hb(std::wstring(dir.begin(),dir.end()),[](auto&){});
    assert(hb.active());
    while(!asks&&groupClock()-start<6000){
        hb.live();guard.sample(groupClock(),true,false,{});
        std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }
    assert(asks==1&&probes==3&&record=='1');
    const bool wide=expectedGroup==4;
    const auto mode=uint8_t(expectedGroup<=2?3:1);
    assert(guard.sample(groupClock(),true,true,{true,false,1,mode,wide})==S::Data);
    assert(guard.sample(groupClock(),true,false,{})==(expectedGroup==1?S::Plain:wide?S::Wide:S::Pick));
    assert(guard.sample(groupClock(),true,true,{true,false,2,mode,!wide})==S::Hold);
    while(!stops&&groupClock()-start<7000)std::this_thread::sleep_for(std::chrono::milliseconds(5));
    assert(stops==1&&record=='1'&&guard.state(groupClock())==P::Stopping);
    while(guard.state(groupClock())!=P::Done&&groupClock()-start<12000){
        assert(guard.sample(groupClock(),true,false,{})==S::Hold||guard.state(groupClock())==P::Done);
        std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }
    assert(stops==4&&record=='0'&&guard.sample(groupClock(),true,false,{})==S::Plain);
    std::cout<<"PASS profile "<<expectedGroup<<", real heartbeat thread against mock helper, startup before game, exact file, lost stop, ambiguous refusal, stale reply, retry, record and drain\n";
}

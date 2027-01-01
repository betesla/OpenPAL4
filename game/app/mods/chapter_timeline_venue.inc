// Members of ChapterTimeline::State. All transitions occur at the simulation
// boundary. A second click cannot commit a ticket after the first consumed it.
venue::Selection selection;
bool injected{};
std::size_t testIndex{};
Json testProgram;

void release(){
    if(selection.reserved && venue::live)venue::live->release();
    selection={};
}
void scriptedInput(ChapterHost& h) {
    if(injected || !venue::live || !venue::live->scripted || venue::live->host!=&h)return;
    if(testProgram.is_null()){
        const auto* raw=std::getenv("PAL4_TEST_SCENE_INPUT");
        if(!raw)return;
        testProgram=Json::parse(raw);
    }
    const auto& test=testProgram;
    const auto& s=catalog.all().at(test.at("key").get<std::string>());
    const auto& clicks=test.at("clicks");
    venue::check(!s.interaction.is_null() && clicks.is_array() && clicks.size()<=16,"Invalid scene test");
    if(test.value("timed",false)){
        // Replay through the exact same signed press callback. Time thresholds
        // are relative to the currently playing scene (including PCM time).
        const auto& click=clicks.at(testIndex);
        const auto ms=stage?std::uint64_t(stage->timeline.seconds()*1000.):0;
        const auto& surfaceFrame=surface::frame;
        h.trace<<"scene probe completed="<<testIndex<<" ms="<<ms<<" hits="<<surfaceFrame.hits.size()
               <<" submitted="<<surfaceFrame.submitted;
        for(const auto& hit:surfaceFrame.hits)h.trace<<" slot"<<hit.slot<<"="<<hit.worldZ;
        h.trace<<std::endl;
        if(ms<click.at(2).get<std::uint64_t>())return;
        const auto op=click.at(0).get<std::string>();
        const auto value=click.at(1).get<std::int32_t>();
        venue::check(InvokeUiAction(s.owner,s.controls.at(op),value).has_value(),"Timed action failed");
        injected=++testIndex==clicks.size();
        return;
    }
    injected=true;
    for(const auto& click:clicks){
        const auto op=click.at(0).get<std::string>();
        const auto value=click.at(1).get<std::int32_t>();
        venue::check(InvokeUiAction(s.owner,s.controls.at(op),value).has_value(),"Test action failed");
    }
}
void interaction(ChapterHost& h,const SceneSpec& s,const SceneCommand& cmd){
    auto* wallet=venue::live;
    if(!wallet || wallet->host!=&h || wallet->revision!=contentRevision)return;
    const auto& op=cmd.operation;
    if(op!="npc" && selection.key!=s.key)return;
    if(op=="cancel" || op=="stop"){
        h.trace<<"venue cancel held="<<wallet->held<<std::endl;
        stop();return;
    }
    if(op=="npc" || op=="seat" || op=="cast" || op=="prop"){
        if(selection.reserved || selection.playing)return;
        auto next=selection;
        next.choose(s,op,cmd.value);
        if(op!="cast"){
            enter(h,next.instantiate(s,false),true);
            stage->timeline.pause(true);
        }
        selection=std::move(next);
        h.trace<<"venue select key="<<s.key<<" op="<<op<<" seat="<<selection.seat
               <<" mask="<<selection.mask<<" prop="<<int(selection.prop)<<std::endl;
    }else if(op=="reserve"){
        if(selection.playing || selection.reserved || !selection.mask || !selection.seat)return;
        const auto price=selection.quote(s);
        selection.reserved=wallet->reserve(s.owner,"admission:"+std::to_string(selection.mask)+":"+
                                          std::to_string(selection.seat),price);
        h.trace<<"venue reserve amount="<<price<<" held="<<wallet->held<<std::endl;
    }else if(op=="confirm"){
        if(selection.playing || !selection.reserved || wallet->owner!=s.owner)return;
        enter(h,selection.instantiate(s,true),false,true);
        selection.reserved=false;
        selection.playing=true;
        h.trace<<"venue started key="<<s.key<<" performers="<<std::popcount(selection.mask)
               <<" mask="<<selection.mask<<" seat="<<selection.seat<<std::endl;
    }else if(op=="tip" && selection.playing && cmd.value>selection.tips){
        const int amount=s.interaction.at("tip").get<int>();
        if(wallet->reserve(s.owner,"tip:"+std::to_string(cmd.value),amount)){
            try { if(wallet->confirm())selection.tips=cmd.value; }
            catch(...){wallet->release();throw;}
        }
    }else if(stage && selection.playing){
        if(op=="view")stage->audience=cmd.value!=0;
        else stage->control(cmd);
    }
}

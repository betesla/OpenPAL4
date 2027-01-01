// Included beside scene parsing so ordinary and repertoire camera tracks use
// the same bounds, interpolation and near-plane checks.
void validateRepertoire(const SceneSpec& s) {
    const auto& j=s.interaction;
    fields(j,{"npc","near","alternate","seats","stage","gap","tip","roster","songs","guests","host","server","intro"});
    require(!s.autoStart && !s.loop && s.absolute && !s.map.empty() && s.audio.empty()
            && s.controls.size()==2 && s.controls.contains("choice") && s.controls.contains("stop"),
            "Interactive repertoire requires manual local controls");
    const auto text=[](const Json& v,std::size_t bytes){
        require(v.is_string() && !v.get_ref<const std::string&>().empty() &&
                v.get_ref<const std::string&>().size()<=bytes && v.get_ref<const std::string&>().find('\0')==std::string::npos,"Invalid display text");
    };
    text(j.at("npc"),64);text(j.at("intro"),180);
    if(j.contains("alternate")){
        const auto m=j.at("alternate").get<std::string>();
        require(portable_path(m)&&std::count(m.begin(),m.end(),'/')==1,"Alternate map");
    }
    venue::range(j.at("near"),1,1000);venue::range(j.at("tip"),1,100000);venue::range(j.at("gap"),1,1000);
    const auto point=[](const Json& p,int n){
        require(p.is_array() && p.size()==std::size_t(n),"Repertoire point");
        for(const auto& x:p)number(x,-100000,100000);
    };
    point(j.at("stage"),3);
    const auto& seats=j.at("seats");
    require(seats.is_array() && !seats.empty() && !(seats.size()%2) && seats.size()<=8,"Seat pairs");
    for(const auto& p:seats)point(p,4);
    std::set<std::string> roles,models,families;
    auto bind=[&](const Json& id,std::size_t actions){
        const auto& role=id.get_ref<const std::string&>();
        const auto a=std::find_if(s.actors.begin(),s.actors.end(),[&](const SceneActor& v){return v.id==role;});
        require(a!=s.actors.end() && roles.insert(a->id).second && scene_assets::scoped(a->model) &&
                a->clips.size()==actions,"Role action set");
    };
    bind(j.at("host"),3);bind(j.at("server"),1);
    const auto& guests=j.at("guests");
    require(guests.is_array() && guests.size()<=12,"Guest limit");
    for(const auto& g:guests){
        fields(g,{"id","name","lines"});text(g.at("name"),48);bind(g.at("id"),3);
        require(g.at("lines").is_array() && g.at("lines").size()==2,"Guest lines");
        for(const auto& line:g.at("lines"))text(line,180);
    }
    const auto& roster=j.at("roster");
    require(roster.is_array() && roster.size()<=256,"Roster limit");
    for(const auto& r:roster){
        fields(r,{"id","name","family","price"});text(r.at("family"),80);text(r.at("name"),48);
        const auto model=r.at("id").get<std::string>();
        require(scene_assets::valid(model) && models.insert(model).second,"Roster model");
        families.insert(r.at("family").get<std::string>());
        venue::range(r.at("price"),1,100000);
    }
    require(families.size()>=7,"Six independent preview slots plus a guest");
    const auto& tracks=j.at("songs");
    require(tracks.is_array() && !tracks.empty() && tracks.size()<=10,"Song limit");
    for(const auto& t:tracks){
        fields(t,{"name","audio","duration","clip","camera"});text(t.at("name"),48);
        require(scene_assets::valid(t.at("audio").get<std::string>()) &&
                scene_assets::valid(t.at("clip").get<std::string>()),"Invalid repertoire resource");
        std::vector<std::array<double,7>> camera;
        track(camera,t.at("camera"),number(t.at("duration"),.01,3600));
        for(std::size_t i=0;i<camera.size();++i)cameraSegment(camera[i?i-1:0],camera[i]);
    }
}

// Attach to the actual sampled pose rather than a guessed screen location.
// A gesture slot, not a model name, determines the controlling actor.
void attach(const SceneFrame& f){
    const auto& spec=timeline.spec();
    if(!table || !spec.interaction.contains("props") || (gesture!=0 && gesture!=1))return;
    const auto elapsed=float(timeline.seconds()-began);
    if(elapsed<.02f || elapsed>=2.97f)return;
    const auto& prop=spec.interaction.at("props").at(gesture);
    const std::size_t owner=gesture==0?0:(spec.actors.at(1).clips.size()==3?2:1);
    auto& carrier=*players.at(owner);
    std::vector<Matrix> frames;
    carrier.playback->SampleFrames(frames);
    const auto bone=carrier.actor->dff_source->hierarchy.at(prop.at("wrist").get<unsigned>());
    const auto& pose=f.actors.at(owner);
    const auto world=MultiplyActorMatrices(InstanceMatrix(pose.position,pose.yaw),frames.at(bone));
    auto transform=InstanceMatrix({world[12],world[13],world[14]},pose.yaw);
    const auto tilt=prop.at("tilt").get<float>()*std::clamp((elapsed-.65f)*2.8f,0.f,1.f)*
                    std::clamp((2.38f-elapsed)*2.6f,0.f,1.f);
    const float c=std::cos(tilt),v=std::sin(tilt);
    const float scale=std::clamp(elapsed/.14f,.05f,1.f)*std::clamp((2.97f-elapsed)/.23f,.05f,1.f);
    const Matrix rotation={scale,0,0,0,0,scale*c,scale*v,0,0,-scale*v,scale*c,0,0,0,0,1};
    host.scene_renderer->SetDynamicWorldActorTransform(players.at(players.size()-2+gesture)->handle,
                                                       MultiplyActorMatrices(transform,rotation));
}

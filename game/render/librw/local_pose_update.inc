// Only reached for an explicitly bound per-instance pose operation.
void UpdateLocalPose(rw::HAnimHierarchy& h,portable::LocalPoseScope& scope){
    if(!h.nodeInfo || !h.interpolator || h.numNodes<2 || h.numNodes>256 ||
       h.interpolator->currentInterpKeyFrameSize!=sizeof(rw::HAnimInterpFrame))
        throw std::runtime_error("Unsupported local pose source");
    std::array<portable::LocalJoint,256> joints;
    std::array<int,64> stack{};
    int depth=1,parent=-1;
    stack[0]=-1;
    auto frame=[&](int i){return reinterpret_cast<rw::HAnimInterpFrame*>(h.interpolator->getInterpFrame(i));};
    for(int i=0;i<h.numNodes;++i){
        const auto& info=h.nodeInfo[i];
        auto* f=frame(i);
        joints[i]={info.id,parent,{f->t.x,f->t.y,f->t.z},{f->q.x,f->q.y,f->q.z,f->q.w}};
        if(info.flags&rw::HAnimHierarchy::PUSH){
            if(depth>=64)throw std::runtime_error("Pose parent stack overflow");
            stack[depth++]=parent;
        }
        parent=i;
        if(info.flags&rw::HAnimHierarchy::POP){
            if(!depth)throw std::runtime_error("Pose parent stack underflow");
            parent=stack[--depth];
        }
    }
    scope.evaluate({joints.data(),static_cast<std::size_t>(h.numNodes)});
    struct Restore {
        std::array<rw::HAnimInterpFrame*,256> nodes{};
        std::array<rw::Quat,256> rotations{};
        int count{};
        ~Restore(){for(int i=0;i<count;++i)nodes[i]->q=rotations[i];}
    } restore;
    for(int i=0;i<h.numNodes;++i){
        const auto& q=joints[i].q;
        const auto square=q[0]*q[0]+q[1]*q[1]+q[2]*q[2]+q[3]*q[3];
        if(!(square>.98f && square<1.02f))throw std::runtime_error("Invalid output rotation");
        auto* f=frame(i);
        restore.nodes[i]=f;restore.rotations[i]=f->q;++restore.count;
        f->q={q[0],q[1],q[2],q[3]};
    }
    h.updateMatrices();
}

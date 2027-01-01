// Shared signed camera-director control; package-specific shots are data.
std::optional<CameraDirector> cameraRig;
std::optional<CameraInput> cameraInput;
void resetInput(ChapterHost& h){
 if(cameraInput && cameraInput->valid && h.game_camera){const auto current=h.game_camera->Pose().requested_distance;
  if(std::abs(current-cameraInput->applied)<=std::max(.01f,current*.0001f) && cameraInput->baseline>0)
   h.game_camera->SetExplorationDistance(cameraInput->baseline);
  cameraInput->valid=false;
 }
 cameraLeftConsumed=false;
}
std::string cameraOwner;bool cameraPanel{true},cameraGrid{},cameraHud{},cameraLeftConsumed{};
std::optional<SDL_FingerID> cameraPinch;std::array<float,2> cameraFinger{},cameraPinchPoint{};float cameraSpan{};
Uint32 cameraTick{},cameraOpenedAt{};float cameraDelta{},cameraClearance{};bool cameraClearanceReady{},cameraObstacles{true};
const Actor* cameraBoundActor{};std::optional<unsigned> cameraHead;
void closeCamera(){if(cameraRig && cameraRig->active)(void)pal4::sdl_game::recording::Request(cameraOwner,"stop");if(cameraRig)cameraRig->close();cameraPanel=true;cameraGrid=cameraHud=false;camera_presentation::hideSceneHud=false;camera_presentation::active=false;cameraLeftConsumed=false;cameraPinch.reset();cameraSpan=0;cameraTick=0;cameraClearanceReady=false;cameraBoundActor=nullptr;cameraHead.reset();}
void cameraAction(int action,ChapterHost& h){
 if(!cameraRig)return;auto& c=*cameraRig;
 if(action==7){if(c.active)closeCamera();else if(canObserve(h)){c.open();cameraLeftConsumed=false;camera_presentation::active=true;cameraHud=true;camera_presentation::hideSceneHud=true;cameraOpenedAt=cameraTick=SDL_GetTicks();}return;}
 if(!c.active)return;
 if(action==27){cameraPanel=!cameraPanel;return;}if(action==28){cameraGrid=!cameraGrid;return;}
 if(action==29){cameraHud=!cameraHud;camera_presentation::hideSceneHud=cameraHud;return;}
 if(action==8)c.select((c.selected+int(c.presets.size())-1)%int(c.presets.size()));
 else if(action==9)c.select((c.selected+1)%int(c.presets.size()));
 else if(action==10)c.cycle();else if(action==11)c.paused=!c.paused;
 else if(action==12)c.mirror();else if(action==13)c.mark(false);else if(action==14)c.mark(true);
 else if(action==15)(void)c.play();
 else if(action>=17 && action<=26){const float sign=(action%2)?1.f:-1.f;const int axis=(action-17)/2;
  c.adjust(0,axis==0?sign:0,axis==1?sign:0,0,axis==2?sign:0,axis==3?sign:0,axis==4?sign:0,.25f);}
 else if(action==16){auto state=pal4::sdl_game::recording::Status(cameraOwner);
  (void)pal4::sdl_game::recording::Request(cameraOwner,state.phase=="recording"||state.phase=="starting"?"stop":"start-clean");}
}
void cameraAdvance(){
 const auto now=SDL_GetTicks();const float dt=cameraTick?std::min(.1f,(now-cameraTick)*.001f):0;cameraTick=now;cameraDelta=dt;
 const auto* k=SDL_GetKeyboardState(nullptr);auto axis=[&](SDL_Scancode a,SDL_Scancode b){return float(k[a])-float(k[b]);};
 const float x=axis(SDL_SCANCODE_L,SDL_SCANCODE_J),y=axis(SDL_SCANCODE_I,SDL_SCANCODE_K),pan=axis(SDL_SCANCODE_M,SDL_SCANCODE_N),tilt=axis(SDL_SCANCODE_O,SDL_SCANCODE_U),zoom=axis(SDL_SCANCODE_EQUALS,SDL_SCANCODE_MINUS),lens=axis(SDL_SCANCODE_RIGHTBRACKET,SDL_SCANCODE_LEFTBRACKET),roll=axis(SDL_SCANCODE_APOSTROPHE,SDL_SCANCODE_SEMICOLON);
 if(x||y||pan||tilt||zoom||lens||roll)cameraRig->adjust(x,y,pan,tilt,zoom,lens,roll,dt);else cameraRig->tick(dt);
}
bool cameraProjection(ChapterHost& h,Matrix& matrix){
 try {
  const auto index=*h.controller.State().actor;const auto& player=h.players.Slots().at(index);
  if(!player.actor)throw std::runtime_error("camera actor absent");
  if(cameraBoundActor!=player.actor.get()){cameraBoundActor=player.actor.get();cameraHead=joint(*player.actor,1001u);cameraClearanceReady=false;}
  if(!cameraHead || *cameraHead>=h.player_pose_frames.size())throw std::runtime_error("camera head unavailable");
  const auto world=InstanceMatrix(player.position,player.rotation);
  const auto head=center(MultiplyActorMatrices(world,h.player_pose_frames[*cameraHead]));const auto root=player.position;const auto& shot=cameraRig->frame;
  const float scale=std::clamp((head[1]-root[1])/58.5f,.88f,1.17f),heading=std::atan2(world[8],world[10])+shot.orbit*rad;
  const Vec side{std::sin(heading),0,std::cos(heading)},left{-side[2],0,side[0]};
  Vec target=plus(root,{0,shot.height*scale,0});
  target=plus(target,scaled(difference(difference(head,root),Vec{0,58.5f*scale,0}),CameraEase((shot.height-38.f)/21.f)));
  target=plus(target,scaled(left,-shot.pan*scale));const float span=shot.span*scale;
  float dist=std::max(span/(2*std::tan(shot.fov*.5f*rad)),20.f*scale);
  const float sine=std::clamp(std::max(std::sin(shot.elevation*rad),(root[1]+2*scale-target[1])/dist),-1.f,1.f);
  const float cosine=std::sqrt(std::max(0.f,1-sine*sine));const Vec up0=plus(Vec{0,cosine,0},scaled(side,-sine));
  const float cr=std::cos(shot.roll*rad),sr=std::sin(shot.roll*rad);
  auto camera=h.game_camera->RenderPose(float(h.width)/h.height,0,GameCameraFit::preserve_vertical_widescreen);
  camera.right=scaled(plus(scaled(left,cr),scaled(up0,sr)),-1);camera.up=difference(scaled(up0,cr),scaled(left,sr));
  camera.at=plus(scaled(side,-cosine),Vec{0,-sine,0});auto eye=difference(target,scaled(camera.at,dist));
  const float reach=std::min(span*.38f,32.f*scale);Vec bottom=target,top=target;
  bottom[1]=std::max(root[1]+2.4f*scale,target[1]-reach);top[1]=std::min(head[1]+7.f*scale,target[1]+reach);
  float fraction=1.f;for(const auto& from:std::array<Vec,3>{target,bottom,top})if(cameraObstacles && WorldSegmentBlocked(h.DisplayedScene(),from,eye)){
   float lo=0,hi=1;for(int i=0;i<12;++i){float mid=(lo+hi)*.5f;if(WorldSegmentBlocked(h.DisplayedScene(),from,plus(from,scaled(difference(eye,from),mid))))hi=mid;else lo=mid;}
   fraction=std::min(fraction,lo);
  }
  const float cap=fraction<1?std::max(0.f,dist*fraction-4.f):100000.f;
  cameraClearance=cameraClearanceReady?std::min(cap,cameraClearance+cameraDelta*120.f):cap;cameraClearanceReady=true;
  if(cameraClearance<dist){dist=cameraClearance;if(dist<std::max(17.f*scale,span*.64f))throw std::runtime_error("camera obstructed");eye=difference(target,scaled(camera.at,dist));}
  camera.eye=eye;const float aspect=float(h.width)/h.height;camera.viewWindow={span/(2*dist)*aspect,span/(2*dist)};camera.nearPlane=std::min(camera.nearPlane,1.f);
  lease.camera=camera;lease.slot=index;lease.applied=true;matrix=projection(camera);live::view="camera/director";return true;
 }catch(const std::exception& e){h.trace<<"camera/director fallback "<<e.what()<<std::endl;closeCamera();release();return false;}
}

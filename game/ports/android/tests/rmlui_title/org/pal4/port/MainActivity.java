package org.pal4.port;

// Headless ART contract for the production JNI exports. This class is not an
// Activity or an APK replacement; it never starts/stops the installed game.
import android.content.res.AssetManager;
import android.content.res.Resources;
import android.opengl.EGL14;
import android.opengl.EGLConfig;
import android.opengl.EGLContext;
import android.opengl.EGLDisplay;
import android.opengl.EGLSurface;
import android.opengl.GLES20;
import android.opengl.GLES30;
import java.io.File;
import java.io.FileOutputStream;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import org.json.JSONObject;

public final class MainActivity {
    private static native long nativeCreate(AssetManager assets,String directory,String scene,String gameData,boolean trace,int samples);
    private static native void nativeSurfaceCreated(long session);
    private static native void nativeResize(long session,int width,int height);
    private static native void nativeDraw(long session);
    private static native String nativeStatus(long session);
    private static native boolean nativeMenuActive(long session);
    private static native void nativeMenuKey(long session,int command);
    private static native void nativeCeguiPointer(long session,int action,float x,float y,int width,int height);
    private static native void nativeDestroy(long session);
    private static native String nativeNextMedia(long session);
    private static native String nativeNextDialog(long session);
    private static native String nativeNextTutorial(long session);
    private static native boolean nativeUsesNativeDialogue();
    private static native void nativeDialogConfirm(long session,long generation,long id);
    private static native void nativeTutorialScroll(long session,float pixels);
    private static native byte[] nativeTakeMediaBytes(long session);
    private static native void nativeMediaResult(long session,long generation,long id,boolean success,String error);
    private static void check(boolean value,String why){if(!value)throw new IllegalStateException(why);}
    private static final class Device {
        final EGLDisplay display;final EGLConfig config;EGLContext context;EGLSurface surface;
        Device(EGLDisplay d,EGLConfig c){display=d;config=c;context=EGL14.eglCreateContext(d,c,EGL14.EGL_NO_CONTEXT,new int[]{EGL14.EGL_CONTEXT_CLIENT_VERSION,3,EGL14.EGL_NONE},0);
            surface=EGL14.eglCreatePbufferSurface(d,c,new int[]{EGL14.EGL_WIDTH,800,EGL14.EGL_HEIGHT,600,EGL14.EGL_NONE},0);current();GLES20.glViewport(0,0,800,600);}
        void current(){check(EGL14.eglMakeCurrent(display,surface,surface,context),"make test context current");}
        void detach(){check(EGL14.eglMakeCurrent(display,EGL14.EGL_NO_SURFACE,EGL14.EGL_NO_SURFACE,EGL14.EGL_NO_CONTEXT),"detach test context");}
        void close(){detach();check(EGL14.eglDestroyContext(display,context)&&EGL14.eglDestroySurface(display,surface),"destroy test context");}
    }
    private static String trace(File directory)throws Exception{return new String(Files.readAllBytes(new File(directory,"runtime.log").toPath()),StandardCharsets.UTF_8);}
    private static int occurrences(String text,String token){int n=0,p=0;while((p=text.indexOf(token,p))>=0){++n;p+=token.length();}return n;}
    private static void draw(long session){nativeDraw(session);check(!nativeStatus(session).contains("加载失败"),nativeStatus(session));check(GLES20.glGetError()==GLES20.GL_NO_ERROR,"JNI title draw GLES error");}
    private static final ByteBuffer pixels=ByteBuffer.allocateDirect(800*600*4);
    private static boolean visibleFrame(){
        pixels.clear();GLES20.glReadPixels(0,0,800,600,GLES20.GL_RGBA,GLES20.GL_UNSIGNED_BYTE,pixels);
        check(GLES20.glGetError()==0,"capture GLES error");int colored=0;
        for(int i=0;i<pixels.capacity();i+=4)if(pixels.get(i)!=0||pixels.get(i+1)!=0||pixels.get(i+2)!=0)if(++colored>10000)return true;
        return false;
    }
    private static void capture(long session,File directory,String name)throws Exception{
        draw(session);check(visibleFrame(),"empty JNI frame");byte[] data=new byte[pixels.capacity()];pixels.position(0);pixels.get(data);
        try(FileOutputStream file=new FileOutputStream(new File(directory,name+".rgba"))){file.write(data);}
    }
    private static int pumpMedia(long session,File output)throws Exception{
        int completed=0;
        for(int i=0;i<16;++i){String raw=nativeNextMedia(session);if(raw==null)break;JSONObject command=new JSONObject(raw);String kind=command.getString("kind");
            try(FileOutputStream commands=new FileOutputStream(new File(output,"media-commands.jsonl"),true)){commands.write((raw+"\n").getBytes(StandardCharsets.UTF_8));}
            if(kind.equals("cancel"))continue;
            check(kind.equals("movie")||kind.equals("play_music")||kind.equals("pause_music")||kind.equals("resume_music"),"unexpected media operation");
            if(kind.equals("play_music"))nativeTakeMediaBytes(session);
            nativeMediaResult(session,command.getLong("generation"),command.getLong("id"),true,"");++completed;
        }
        return completed;
    }
    private static int statusObservation;
    private static JSONObject settledStatus(long session,File first,File output)throws Exception{
        for(int i=0;i<75;++i){Thread.sleep(17);draw(session);pumpMedia(session,output);}
        byte[] raw=Files.readAllBytes(new File(first,"status.json").toPath());
        File observations=new File(output,"status-observations");check(observations.mkdirs()||observations.isDirectory(),"status observation directory");Files.write(new File(observations,String.format(java.util.Locale.ROOT,"%03d.json",++statusObservation)).toPath(),raw);
        JSONObject source=new JSONObject(new String(raw,StandardCharsets.UTF_8)),summary=new JSONObject();
        for(String key:new String[]{"game_calls","story","scene_ui_game_state","controller_input_mode","controller_enabled","free_control_active","hud_minimap_expanded","hud_visible","hud_backend","hud_rendering_bound","hud_map_enabled","legacy_gameplay_owner","help_visible","help_backend","help_content_view","help_topic_id","help_content_id","help_topic_row","help_content_row","help_topic_count","help_content_count","help_seen","system_visible","system_backend","system_selected","system_snapshot_bytes","system_role_visible","system_warning_visible","tutorial_visible","tutorial_key","gl_error","game_state"})if(source.has(key))summary.put(key,source.get(key));
        for(String key:new String[]{"game_story","system_mission_visible","system_mission_mode","system_mission_rows","system_chapter_rows","system_mission_hover","system_mission_story_scroll"})if(source.has(key))summary.put(key,source.get(key));
        return summary;
    }
    private static void hudClick(long session,Device device,JSONObject points,String name,boolean cancel)throws Exception{
        org.json.JSONArray point=points.getJSONArray(name);float x=(float)point.getDouble(0),y=(float)point.getDouble(1);
        device.detach();nativeCeguiPointer(session,0,x,y,800,600);if(cancel)nativeCeguiPointer(session,3,0,0,0,0);nativeCeguiPointer(session,1,x,y,800,600);device.current();draw(session);
    }
    private static int[] sentinels(int kind){int[] ids=new int[32];if(kind==0)GLES20.glGenBuffers(ids.length,ids,0);else if(kind==1)GLES20.glGenTextures(ids.length,ids,0);else GLES30.glGenVertexArrays(ids.length,ids,0);
        for(int id:ids){if(kind==0){GLES20.glBindBuffer(GLES20.GL_ARRAY_BUFFER,id);GLES20.glBufferData(GLES20.GL_ARRAY_BUFFER,4,null,GLES20.GL_STATIC_DRAW);}else if(kind==1){GLES20.glBindTexture(GLES20.GL_TEXTURE_2D,id);GLES20.glTexImage2D(GLES20.GL_TEXTURE_2D,0,GLES30.GL_RGBA8,1,1,0,GLES20.GL_RGBA,GLES20.GL_UNSIGNED_BYTE,null);}else GLES30.glBindVertexArray(id);}return ids;}
    private static void verify(int[][] objects){for(int kind=0;kind<objects.length;++kind)for(int id:objects[kind])check(kind==0?GLES20.glIsBuffer(id):kind==1?GLES20.glIsTexture(id):GLES30.glIsVertexArray(id),"Session retirement deleted replacement-device objects");}
    public static void main(String[] args){
        try{run(args);}catch(Throwable error){error.printStackTrace(System.err);System.exit(1);}
    }
    private static void run(String[] args)throws Exception{
        check(args.length==5||args.length==6||((args.length==8||args.length==9)&&args[5].equals("--gameflow"))||(args.length==7&&args[5].equals("--missing-assets")),"usage: LIB_DIRECTORY OUTPUT GAME_DATA SOURCE_NEWGAME_CENTER_X Y [--gameflow [SOURCE_TUTORIAL_CENTER_X Y] | --missing-assets VALID_GAME_DATA]");
        System.load(args[0]+"/libc++_shared.so");System.load(args[0]+"/libpal4_android.so");check(nativeUsesNativeDialogue(),"native dialogue capability missing");
        File output=new File(args[1]);check(output.mkdirs()||output.isDirectory(),"create output");
        float x=Float.parseFloat(args[3]),y=Float.parseFloat(args[4]);
        EGLDisplay display=EGL14.eglGetDisplay(EGL14.EGL_DEFAULT_DISPLAY);check(EGL14.eglInitialize(display,new int[2],0,new int[2],0),"EGL initialize");
        EGLConfig[] configs=new EGLConfig[1];int[] count=new int[1];check(EGL14.eglChooseConfig(display,new int[]{EGL14.EGL_SURFACE_TYPE,EGL14.EGL_PBUFFER_BIT,EGL14.EGL_RENDERABLE_TYPE,0x40,EGL14.EGL_RED_SIZE,8,EGL14.EGL_GREEN_SIZE,8,EGL14.EGL_BLUE_SIZE,8,EGL14.EGL_ALPHA_SIZE,8,EGL14.EGL_DEPTH_SIZE,24,EGL14.EGL_NONE},0,configs,0,1,count,0)&&count[0]>0,"choose EGL pbuffer config");
        Device device=new Device(display,configs[0]);File first=new File(output,"first");check(first.mkdir(),"fresh first Session directory");
        long session=nativeCreate(Resources.getSystem().getAssets(),first.toString(),"menu",args[2],false,0);check(session!=0,"nativeCreate");
        nativeSurfaceCreated(session);nativeResize(session,800,600);
        if(args.length==7){
            check(nativeStatus(session).contains("missing generated UI resource: sprites.txt"),"missing title deployment did not fail explicitly");
            nativeDraw(session);check(!nativeMenuActive(session)&&GLES20.glGetError()==0,"missing title deployment fell back to a legacy menu");
            device.detach();nativeDestroy(session);device.current();
            File recovery=new File(output,"recovery");check(recovery.mkdir(),"fresh recovery Session directory");
            session=nativeCreate(Resources.getSystem().getAssets(),recovery.toString(),"menu",args[6],false,0);
            nativeSurfaceCreated(session);nativeResize(session,800,600);capture(session,output,"menu-recovery");check(nativeMenuActive(session),"failed host poisoned a subsequent Session");
            device.detach();nativeDestroy(session);device.current();device.close();check(EGL14.eglTerminate(display),"EGL terminate recovery");
            JSONObject report=new JSONObject();report.put("status","passed");report.put("scope","production JNI missing deployment and subsequent Session recovery");report.put("missing_assets_explicit_failure",true);report.put("legacy_fallback",false);report.put("subsequent_session_recovered",true);report.put("activity_started",false);report.put("all_ui_migrated",false);
            Files.write(new File(output,"acceptance.json").toPath(),report.toString(2).getBytes(StandardCharsets.UTF_8));System.out.println("PASS production JNI deployment failure and recovery");return;
        }
        capture(session,output,"menu");check(nativeMenuActive(session),"real menu missing");
        // These are exactly the production JNI methods; events arrive without
        // current EGL and must be consumed in this draw frame, before the action.
        device.detach();for(int i=0;i<5;++i)nativeMenuKey(session,1);nativeMenuKey(session,0);
        check(!trace(first).contains("Introduction page opened"),"queued input prematurely changed page");device.current();draw(session);capture(session,output,"about");
        check(trace(first).contains("chapter menu backend=rmlui action=5")&&trace(first).contains("Introduction page opened backend=rmlui records=18"),"real menu did not open source Introduction controller");
        nativeMenuKey(session,0);capture(session,output,"about-panel");nativeMenuKey(session,3);draw(session);
        check(!trace(first).contains("Introduction page closed"),"first Back skipped panel layer");nativeMenuKey(session,3);capture(session,output,"menu-return");
        check(occurrences(trace(first),"Introduction page closed; main menu restored backend=rmlui")==1,"second Back did not return once");
        device.detach();nativeCeguiPointer(session,0,x,y,800,600);nativeCeguiPointer(session,3,0,0,0,0);nativeCeguiPointer(session,1,x,y,800,600);device.current();draw(session);
        check(nativeMenuActive(session)&&!trace(first).contains("chapter menu backend=rmlui action=0"),"touch cancellation activated NewGame");
        // Queue stale input, physically replace EGL, then invoke the real
        // nativeSurfaceCreated owner path with new-device objects already live.
        device.detach();nativeCeguiPointer(session,0,x,y,800,600);nativeCeguiPointer(session,1,x,y,800,600);device.close();device=new Device(display,configs[0]);
        int[][] objects={sentinels(0),sentinels(1),sentinels(2)};nativeSurfaceCreated(session);nativeResize(session,800,600);capture(session,output,"menu-recreated");verify(objects);
        check(nativeMenuActive(session)&&occurrences(trace(first),"main menu ready backend=rmlui")==2&&!trace(first).contains("chapter menu backend=rmlui action=0"),"stale input survived context recreation");
        boolean gameflow=args.length==6||args.length==8||args.length==9;int completions=0;boolean tutorialFlow=args.length==8||args.length==9;int tutorialKey=0;
        // The same source-XML point used by the cancelled gesture must also
        // produce a real action, so a missed hit cannot make cancellation pass.
        device.detach();nativeCeguiPointer(session,0,x,y,800,600);nativeCeguiPointer(session,1,x,y,800,600);device.current();draw(session);
        check(trace(first).contains("chapter menu backend=rmlui action=0"),"positive source pointer did not activate NewGame");
        if(gameflow){
            boolean loaded=false;
            for(int frame=0;frame<1500&&!loaded;++frame){
                Thread.sleep(17);draw(session);completions+=pumpMedia(session,output);
                loaded=trace(first).contains("chapter Loading progress=1 backend=rmlui");
            }
            check(loaded,"actual NewGame never reached RmlUi Loading completion");
            boolean sceneVisible=false;
            for(int frame=0;frame<600&&!sceneVisible;++frame){Thread.sleep(17);draw(session);completions+=pumpMedia(session,output);sceneVisible=visibleFrame();}
            check(sceneVisible,"loaded scene never became visible after original fade");
            check(trace(first).contains("chapter Loading closed backend=rmlui"),"actual loading owner did not close");
            // Follow the real script beyond its fade, rather than accepting a
            // barely nonblack transition as a usable game presentation.
            boolean dialogue=false;
            for(int frame=0;frame<600&&!dialogue;++frame){Thread.sleep(17);draw(session);completions+=pumpMedia(session,output);dialogue=trace(first).contains("game call 240 story 10100");}
            check(dialogue&&trace(first).contains("android dialogue renderer=RmlUi original XML/shared service"),"original first dialogue did not reach its existing native consumer");
            JSONObject observed=null;boolean revealed=false;
            for(int frame=0;frame<600&&!revealed;++frame){
                Thread.sleep(17);draw(session);completions+=pumpMedia(session,output);
                for(int i=0;i<3;++i){String raw=nativeNextDialog(session);if(raw==null)break;JSONObject view=new JSONObject(raw);if(view.optBoolean("visible"))observed=view;}
                revealed=observed!=null&&observed.optBoolean("configured")&&observed.getInt("shown")==observed.getInt("page_end")&&observed.has("typing")&&observed.getJSONObject("typing").getBoolean("finished");
            }
            check(revealed,"original typewriter never naturally finished its first page");
            Files.write(new File(output,"dialogue-source.json").toPath(),observed.toString(2).getBytes(StandardCharsets.UTF_8));
            capture(session,output,"loaded-scene");
            if(tutorialFlow){
                // Recreate the actual game owner while a naturally completed
                // dialogue is still waiting. The original service must survive.
                device.close();device=new Device(display,configs[0]);objects=new int[][]{sentinels(0),sentinels(1),sentinels(2)};
                nativeSurfaceCreated(session);nativeResize(session,800,600);capture(session,output,"dialogue-recreated");verify(objects);
                check(occurrences(trace(first),"game call 240 story 10100")==1,"device rebuild restarted original dialogue script");
                JSONObject current=observed,tutorial=null;
                for(int frame=0;frame<7200&&tutorial==null;++frame){
                    if(frame%12==0&&current!=null&&current.optBoolean("visible")&&current.optBoolean("configured"))nativeDialogConfirm(session,current.getLong("generation"),current.getLong("id"));
                    Thread.sleep(17);draw(session);completions+=pumpMedia(session,output);
                    String raw=nativeNextDialog(session);if(raw!=null)current=new JSONObject(raw);
                    raw=nativeNextTutorial(session);if(raw!=null){JSONObject next=new JSONObject(raw);if(next.optBoolean("visible")&&next.optBoolean("waiting"))tutorial=next;}
                }
                check(tutorial!=null&&tutorial.optBoolean("native_rendering")&&tutorial.optBoolean("modal"),"original tutorial did not reach native modal view");
                check(trace(first).contains("android tutorial/hint renderer=RmlUi original XML/shared services"),"tutorial did not use ordinary RmlUi view");
                tutorialKey=tutorial.getInt("key");Files.write(new File(output,"tutorial-source.json").toPath(),tutorial.toString(2).getBytes(StandardCharsets.UTF_8));capture(session,output,"opening-tutorial");
                float tx=Float.parseFloat(args[6]),ty=Float.parseFloat(args[7]);
                device.detach();nativeTutorialScroll(session,40);nativeCeguiPointer(session,0,tx,ty,800,600);nativeCeguiPointer(session,3,0,0,0,0);nativeCeguiPointer(session,1,tx,ty,800,600);device.current();draw(session);
                String update=nativeNextTutorial(session);check(update==null||new JSONObject(update).optBoolean("visible"),"cancelled tutorial pointer closed original wait");
                // Stale BtnOk input must not close the service after physical
                // context replacement. Then the same source point must close it.
                device.detach();nativeCeguiPointer(session,0,tx,ty,800,600);nativeCeguiPointer(session,1,tx,ty,800,600);device.close();device=new Device(display,configs[0]);objects=new int[][]{sentinels(0),sentinels(1),sentinels(2)};
                nativeSurfaceCreated(session);nativeResize(session,800,600);capture(session,output,"tutorial-recreated");verify(objects);
                update=nativeNextTutorial(session);check(update==null||new JSONObject(update).optBoolean("visible"),"stale click survived tutorial context recreation");
                int callsBefore=occurrences(trace(first),"game call ");
                device.detach();nativeCeguiPointer(session,0,tx,ty,800,600);nativeCeguiPointer(session,1,tx,ty,800,600);device.current();draw(session);
                boolean closed=false,resumed=false;
                for(int frame=0;frame<300&&(!closed||!resumed);++frame){
                    Thread.sleep(17);draw(session);completions+=pumpMedia(session,output);update=nativeNextTutorial(session);
                    if(update!=null){JSONObject next=new JSONObject(update);closed=!next.optBoolean("visible")||next.getLong("id")!=tutorial.getLong("id");}
                    resumed=occurrences(trace(first),"game call ")>callsBefore;
                }
                check(closed&&resumed,"source BtnOk did not retire original script wait and resume game");
                check(!trace(first).contains("android dialogue renderer=CEGUI"),"modern dialogue created legacy consumer");capture(session,output,"tutorial-closed");
            }
        }
        if(args.length==9){
            JSONObject points=new JSONObject(new String(Files.readAllBytes(new File(args[8]).toPath()),StandardCharsets.UTF_8));
            JSONObject initial=settledStatus(session,first,output);check(initial.getBoolean("hud_visible")&&initial.getString("hud_backend").equals("rmlui")&&!initial.getBoolean("legacy_gameplay_owner"),"modern HUD required a legacy gameplay System");
            int mode=initial.getInt("controller_input_mode");boolean expanded=initial.getBoolean("hud_minimap_expanded");capture(session,output,"hud-initial");
            hudClick(session,device,points,"BtnRun",true);JSONObject cancelled=settledStatus(session,first,output);check(cancelled.getInt("controller_input_mode")==mode,"cancelled HUD run click changed original mode");
            hudClick(session,device,points,"BtnRun",false);JSONObject runMode=settledStatus(session,first,output);check(runMode.getInt("controller_input_mode")!=mode,"source HUD run button did not invoke original movement rule");
            hudClick(session,device,points,"BtnMinimap",false);JSONObject collapsed=settledStatus(session,first,output);check(collapsed.getBoolean("hud_minimap_expanded")!=expanded,"source minimap button did not toggle original state");capture(session,output,"hud-map-toggled");
            hudClick(session,device,points,"BtnMinimap",false);JSONObject restored=settledStatus(session,first,output);check(restored.getBoolean("hud_minimap_expanded")==expanded,"second minimap click did not restore original state");
            hudClick(session,device,points,"BtnHelp",true);check(!nativeMenuActive(session),"cancelled HUD Help opened a modal");
            hudClick(session,device,points,"BtnHelp",false);JSONObject help=settledStatus(session,first,output);check(help.getBoolean("help_visible")&&help.getInt("scene_ui_game_state")==10&&!help.getBoolean("legacy_gameplay_owner")&&help.getString("help_backend").equals("rmlui"),"modern Help required legacy gameplay owner");capture(session,output,"help-topics-rmlui");
            device.detach();nativeMenuKey(session,0);device.current();draw(session);JSONObject helpBody=settledStatus(session,first,output);check(helpBody.getBoolean("help_content_view")&&!helpBody.getJSONArray("help_seen").toString().equals(help.getJSONArray("help_seen").toString()),"original Help Enter did not publish text and commit read flag");capture(session,output,"help-body-rmlui");
            hudClick(session,device,points,"HelpClose",true);JSONObject helpCancelled=settledStatus(session,first,output);check(helpCancelled.getBoolean("help_visible"),"cancelled Help close activated");
            hudClick(session,device,points,"HelpClose",false);JSONObject helpXClosed=settledStatus(session,first,output);check(!helpXClosed.getBoolean("help_visible")&&helpXClosed.getInt("scene_ui_game_state")==1,"Help X did not close whole content frame");
            hudClick(session,device,points,"BtnHelp",false);device.detach();nativeMenuKey(session,0);device.current();draw(session);JSONObject helpReopened=settledStatus(session,first,output);check(helpReopened.getBoolean("help_content_view")&&helpReopened.getInt("help_content_id")==helpBody.getInt("help_content_id")&&helpReopened.getJSONArray("help_seen").toString().equals(helpBody.getJSONArray("help_seen").toString()),"Help read state did not survive reopen");
            nativeMenuKey(session,3);JSONObject helpBack=settledStatus(session,first,output);check(helpBack.getBoolean("help_visible")&&!helpBack.getBoolean("help_content_view")&&helpBack.getInt("scene_ui_game_state")==10,"first Help Back skipped topic layer");
            nativeMenuKey(session,3);JSONObject helpClosed=settledStatus(session,first,output);check(!helpClosed.getBoolean("help_visible")&&helpClosed.getInt("scene_ui_game_state")==1,"Help did not return to original scene");
            hudClick(session,device,points,"BtnSystem",false);JSONObject system=settledStatus(session,first,output);check(system.getInt("scene_ui_game_state")==2&&system.getInt("system_snapshot_bytes")==800*600*4&&system.getString("system_backend").equals("rmlui")&&!system.getBoolean("legacy_gameplay_owner")&&system.getBoolean("system_role_visible"),"System did not enter ordinary state2 without legacy owner");capture(session,output,"hud-system-rmlui");
            String systemTutorialRaw=nativeNextTutorial(session);check(systemTutorialRaw!=null,"first System entry did not publish its original tutorial");
            JSONObject systemTutorial=new JSONObject(systemTutorialRaw);check(systemTutorial.optBoolean("visible")&&systemTutorial.optBoolean("native_rendering")&&systemTutorial.getInt("key")==1,"unexpected first-System tutorial state");
            Files.write(new File(output,"system-tutorial-source.json").toPath(),systemTutorial.toString(2).getBytes(StandardCharsets.UTF_8));
            float sx=Float.parseFloat(args[6]),sy=Float.parseFloat(args[7]);device.detach();nativeCeguiPointer(session,0,sx,sy,800,600);nativeCeguiPointer(session,1,sx,sy,800,600);device.current();draw(session);
            JSONObject afterSystemTutorial=settledStatus(session,first,output);capture(session,output,"system-role-rmlui");check(afterSystemTutorial.getInt("scene_ui_game_state")==2&&afterSystemTutorial.getBoolean("system_role_visible")&&!afterSystemTutorial.getBoolean("legacy_gameplay_owner"),"closing first-System tutorial lost ordinary role page");
            nativeMenuKey(session,3);JSONObject roleBack=settledStatus(session,first,output);check(roleBack.getInt("scene_ui_game_state")==2&&!roleBack.getBoolean("system_role_visible"),"first System Back did not return from role page to toolbar");capture(session,output,"hud-system-toolbar-rmlui");
            hudClick(session,device,points,"SystemHelp",false);JSONObject systemHelp=settledStatus(session,first,output);check(systemHelp.getBoolean("help_visible")&&systemHelp.getInt("scene_ui_game_state")==2&&systemHelp.getString("help_backend").equals("rmlui")&&!systemHelp.getBoolean("legacy_gameplay_owner"),"System did not use the shared ordinary Help page");capture(session,output,"system-help-rmlui");
            hudClick(session,device,points,"HelpClose",false);JSONObject systemHelpClosed=settledStatus(session,first,output);check(!systemHelpClosed.getBoolean("help_visible")&&systemHelpClosed.getInt("scene_ui_game_state")==2,"closing System child Help left parent System");
            hudClick(session,device,points,"SystemTask",true);check(!settledStatus(session,first,output).optBoolean("system_mission_visible"),"cancelled Task click opened page");
            hudClick(session,device,points,"SystemTask",false);JSONObject mission=settledStatus(session,first,output);
            check(mission.getInt("scene_ui_game_state")==2&&mission.getBoolean("system_mission_visible")&&mission.getBoolean("system_mission_mode")&&mission.getInt("system_mission_rows")>0&&!mission.getBoolean("legacy_gameplay_owner"),"original Task action did not open ordinary assigned missions");
            String missionTutorialRaw=nativeNextTutorial(session);check(missionTutorialRaw!=null,"Mission tutorial missing");JSONObject missionTutorial=new JSONObject(missionTutorialRaw);
            check(missionTutorial.getInt("key")==6&&missionTutorial.optBoolean("native_rendering"),"wrong Mission tutorial");Files.write(new File(output,"mission-tutorial-source.json").toPath(),missionTutorial.toString(2).getBytes(StandardCharsets.UTF_8));
            device.detach();nativeCeguiPointer(session,0,sx,sy,800,600);nativeCeguiPointer(session,1,sx,sy,800,600);device.current();draw(session);capture(session,output,"mission-rmlui");
            hudClick(session,device,points,"MissionScenario",true);check(settledStatus(session,first,output).getBoolean("system_mission_mode"),"cancelled chapter tab activated");
            hudClick(session,device,points,"MissionScenario",false);JSONObject chapters=settledStatus(session,first,output);
            check(chapters.getInt("game_story")==10201&&!chapters.getBoolean("system_mission_mode")&&chapters.getInt("system_chapter_rows")==0&&chapters.getInt("system_mission_rows")==0,"exact first StoryDesc threshold must stay hidden");capture(session,output,"mission-chapters-rmlui");
            nativeMenuKey(session,0);JSONObject chapterCapture=settledStatus(session,first,output);nativeMenuKey(session,1);JSONObject chapterScroll=settledStatus(session,first,output);capture(session,output,"mission-chapter-scroll-rmlui");
            nativeMenuKey(session,3);nativeMenuKey(session,3);JSONObject missionBack=settledStatus(session,first,output);
            check(missionBack.getInt("scene_ui_game_state")==2&&!missionBack.getBoolean("system_mission_visible"),"Mission layered Back did not return toolbar");
            hudClick(session,device,points,"SystemTask",false);JSONObject missionReopened=settledStatus(session,first,output);
            check(missionReopened.getBoolean("system_mission_visible")&&missionReopened.getBoolean("system_mission_mode")&&!missionReopened.getBoolean("tutorial_visible"),"Mission reopen repeated tutorial or lost default tab");
            hudClick(session,device,points,"SystemHelp",false);JSONObject missionHelp=settledStatus(session,first,output);check(missionHelp.getBoolean("help_visible")&&missionHelp.getInt("scene_ui_game_state")==2,"Mission Help lost parent state");
            hudClick(session,device,points,"HelpClose",false);check(settledStatus(session,first,output).getBoolean("system_mission_visible"),"Mission Help close lost parent page");
            nativeMenuKey(session,3);nativeMenuKey(session,3);JSONObject missionClosed=settledStatus(session,first,output);check(!missionClosed.getBoolean("system_mission_visible")&&missionClosed.getInt("scene_ui_game_state")==2,"Mission reopen Back did not return toolbar");
            JSONObject missionReport=new JSONObject();missionReport.put("opened",mission);missionReport.put("chapters",chapters);missionReport.put("chapter_capture",chapterCapture);missionReport.put("chapter_scroll",chapterScroll);missionReport.put("back",missionBack);missionReport.put("reopened",missionReopened);missionReport.put("help",missionHelp);missionReport.put("closed",missionClosed);
            Files.write(new File(output,"mission-states.json").toPath(),missionReport.toString(2).getBytes(StandardCharsets.UTF_8));
            nativeMenuKey(session,3);JSONObject systemClosed=settledStatus(session,first,output);check(systemClosed.getInt("scene_ui_game_state")==1,"second System Back did not return to original scene");
            hudClick(session,device,points,"BtnSystem",false);JSONObject systemReopened=settledStatus(session,first,output);
            check(systemReopened.getInt("scene_ui_game_state")==2&&systemReopened.getBoolean("system_role_visible")&&!systemReopened.optBoolean("tutorial_visible")&&!systemReopened.getBoolean("legacy_gameplay_owner"),"ordinary System reopen lost role or repeated tutorial");capture(session,output,"system-reopened-rmlui");
            hudClick(session,device,points,"SystemClose",true);JSONObject systemCancelled=settledStatus(session,first,output);check(systemCancelled.getInt("scene_ui_game_state")==2,"cancelled System close changed state");
            hudClick(session,device,points,"SystemClose",false);JSONObject systemXClosed=settledStatus(session,first,output);check(systemXClosed.getInt("scene_ui_game_state")==1&&!systemXClosed.getBoolean("system_visible"),"source System X did not return to scene");
            org.json.JSONArray runPoint=points.getJSONArray("BtnRun");device.detach();nativeCeguiPointer(session,0,(float)runPoint.getDouble(0),(float)runPoint.getDouble(1),800,600);nativeCeguiPointer(session,1,(float)runPoint.getDouble(0),(float)runPoint.getDouble(1),800,600);
            device.close();device=new Device(display,configs[0]);objects=new int[][]{sentinels(0),sentinels(1),sentinels(2)};nativeSurfaceCreated(session);nativeResize(session,800,600);
            JSONObject recreated=settledStatus(session,first,output);verify(objects);check(recreated.getInt("controller_input_mode")==systemClosed.getInt("controller_input_mode")&&!recreated.getBoolean("legacy_gameplay_owner"),"stale HUD click or old gameplay owner survived recreation");capture(session,output,"hud-recreated");
            hudClick(session,device,points,"BtnRun",false);JSONObject finalHud=settledStatus(session,first,output);check(finalHud.getInt("controller_input_mode")!=recreated.getInt("controller_input_mode"),"recreated HUD lost real input");
            JSONObject hudReport=new JSONObject();hudReport.put("initial",initial);hudReport.put("cancelled",cancelled);hudReport.put("run",runMode);hudReport.put("collapsed",collapsed);hudReport.put("restored",restored);hudReport.put("help",help);hudReport.put("help_body",helpBody);hudReport.put("help_cancelled",helpCancelled);hudReport.put("help_x_closed",helpXClosed);hudReport.put("help_reopened",helpReopened);hudReport.put("help_back",helpBack);hudReport.put("help_closed",helpClosed);hudReport.put("system",system);hudReport.put("system_role_back",roleBack);hudReport.put("system_help",systemHelp);hudReport.put("system_help_closed",systemHelpClosed);hudReport.put("system_closed",systemClosed);hudReport.put("system_reopened",systemReopened);hudReport.put("system_cancelled",systemCancelled);hudReport.put("system_x_closed",systemXClosed);hudReport.put("recreated",recreated);hudReport.put("final",finalHud);
            Files.write(new File(output,"hud-states.json").toPath(),hudReport.toString(2).getBytes(StandardCharsets.UTF_8));
        }
        device.detach();nativeDestroy(session);device.current();verify(objects);check(!trace(first).contains("\nerror="),"Session error");
        File second=new File(output,"second");check(second.mkdir(),"fresh second Session directory");session=nativeCreate(Resources.getSystem().getAssets(),second.toString(),"menu",args[2],false,0);
        nativeSurfaceCreated(session);nativeResize(session,800,600);draw(session);check(nativeMenuActive(session),"second Session menu missing");device.detach();nativeDestroy(session);device.current();verify(objects);device.close();check(EGL14.eglTerminate(display),"EGL terminate");
        JSONObject report=new JSONObject();report.put("status","passed");report.put("scope","production Android JNI menu/Loading/dialogue/text views via headless ART/EGL");report.put("menu_about_back",true);report.put("queued_input_without_context",true);report.put("touch_cancel",true);report.put("positive_source_pointer_action",true);report.put("real_session_context_recreated",true);report.put("stale_input_dropped",true);report.put("second_session_reopened",true);report.put("actual_newgame_loading",gameflow);report.put("original_first_dialogue",gameflow);report.put("original_dialogue_page_naturally_revealed",gameflow);report.put("dialogue_backend",gameflow?"rmlui":"not exercised");report.put("original_tutorial_flow",tutorialFlow);report.put("original_tutorial_key",tutorialKey);report.put("dialogue_context_recreated",tutorialFlow);report.put("tutorial_context_recreated",tutorialFlow);report.put("tutorial_stale_input_dropped",tutorialFlow);report.put("tutorial_cancel_and_positive_close",tutorialFlow);report.put("tutorial_script_resumed",tutorialFlow);report.put("diagnostic_media_completions",completions);report.put("hud_flow",args.length==9);report.put("hud_backend",args.length==9?"rmlui":"not exercised");report.put("help_backend",args.length==9?"rmlui":"not exercised");report.put("system_backend",args.length==9?"rmlui":"not exercised");report.put("activity_started",false);report.put("all_ui_migrated",false);
        Files.write(new File(output,"acceptance.json").toPath(),report.toString(2).getBytes(StandardCharsets.UTF_8));System.out.println("PASS production JNI view contract");
    }
}

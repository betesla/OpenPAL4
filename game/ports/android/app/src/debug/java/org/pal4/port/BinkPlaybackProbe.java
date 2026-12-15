package org.pal4.port;

import android.app.Activity;
import android.graphics.SurfaceTexture;
import android.os.Bundle;
import android.os.Handler;
import android.util.Log;
import android.view.Surface;
import android.view.TextureView;
import java.io.File;

public final class BinkPlaybackProbe extends Activity implements TextureView.SurfaceTextureListener {
    static {System.loadLibrary("pal4_android");}
    private Surface surface;private BinkPlayer player;private boolean foreground;
    @Override public void onCreate(Bundle state){super.onCreate(state);TextureView view=new TextureView(this);view.setSurfaceTextureListener(this);setContentView(view);}
    @Override protected void onResume(){super.onResume();foreground=true;if(player!=null)player.pause(false);}
    @Override protected void onPause(){foreground=false;if(player!=null)player.pause(true);super.onPause();}
    @Override public void onSurfaceTextureAvailable(SurfaceTexture texture,int width,int height){
        surface=new Surface(texture);String member=getIntent().getStringExtra("member");if(member==null)member="1A.bik";
        player=new BinkPlayer(new File(getExternalFilesDir(null),"PAL4/gamedata/videoa.cpk").getAbsolutePath(),member,surface,(success,error,frames,audioFrames)->{
            Log.i("PAL4BinkPlayback","completed="+success+" frames="+frames+" audio_frames="+audioFrames+" error="+error);finish();});
        player.pause(!foreground);player.start();
        if(getIntent().getBooleanExtra("pause_test",false))new Handler().postDelayed(()->{if(player==null)return;player.pause(true);Log.i("PAL4BinkPlayback","test_paused");new Handler().postDelayed(()->{if(player!=null){player.pause(false);Log.i("PAL4BinkPlayback","test_resumed");}},2000);},3000);
    }
    @Override public void onSurfaceTextureSizeChanged(SurfaceTexture texture,int width,int height){}
    @Override public boolean onSurfaceTextureDestroyed(SurfaceTexture texture){if(player!=null){player.stop();player=null;}if(surface!=null){surface.release();surface=null;}return true;}
    @Override public void onSurfaceTextureUpdated(SurfaceTexture texture){}
}

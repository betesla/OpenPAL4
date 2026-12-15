package org.pal4.port;

import android.app.Activity;
import android.os.Bundle;
import android.util.Log;
import android.widget.FrameLayout;
import org.json.JSONObject;

public final class BinkControllerProbe extends Activity {
    static {System.loadLibrary("pal4_android");}
    private MediaController media;
    private MovementControls controls;
    @Override public void onCreate(Bundle state){super.onCreate(state);FrameLayout root=new FrameLayout(this);media=new MediaController(this,GameDataDirectory.open(this,getIntent().getStringExtra("storage")),root,(generation,id,success,error)->{
        Log.i("PAL4BinkController","generation="+generation+" id="+id+" success="+success+" error="+error);finish();},(generation,id,event,error)->{});
        controls=new MovementControls(this,(x,y)->{},pressed->{},(code,pressed)->{if(pressed && code==android.view.KeyEvent.KEYCODE_BUTTON_X)media.skipMovie();});
        controls.setMovieVisible(true);
        root.addView(controls,new FrameLayout.LayoutParams(-1,-1));setContentView(root);
        try{String member=getIntent().getStringExtra("member");if(member==null)member="1A.bik";media.execute(new JSONObject().put("kind","movie").put("generation",1).put("id",42).put("movie",member).toString(),null);}
        catch(Exception error){Log.e("PAL4BinkController","启动失败",error);finish();}
    }
    @Override protected void onResume(){super.onResume();if(media!=null)media.onResume();}
    @Override protected void onPause(){if(controls!=null)controls.reset();if(media!=null)media.onPause();super.onPause();}
    @Override protected void onDestroy(){if(media!=null)media.release();super.onDestroy();}
}

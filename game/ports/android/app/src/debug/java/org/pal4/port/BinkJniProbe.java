package org.pal4.port;

import android.app.Activity;
import android.os.Bundle;
import android.util.Log;
import java.io.File;

public final class BinkJniProbe extends Activity {
    static {System.loadLibrary("pal4_android");}
    @Override public void onCreate(Bundle state){super.onCreate(state);new Thread(()->{
        String member=getIntent().getStringExtra("member");if(member==null)member="1A.bik";
        try(BinkNative decoder=new BinkNative(new File(getExternalFilesDir(null),"PAL4/gamedata/videoa.cpk").getAbsolutePath(),member)){
            int video=0,audio=0;BinkNative.Frame frame;
            while((video<20 || audio<20) && (frame=decoder.next())!=null){
                if(frame.kind==0){if(frame.bytes.length!=frame.width*frame.height*4)throw new IllegalStateException("画面大小不符");video++;}
                else{if(frame.bytes.length==0 || frame.bytes.length%4!=0)throw new IllegalStateException("音频大小不符");audio++;}
            }
            if(video<20 || audio<20)throw new IllegalStateException("解码帧不足");Log.i("PAL4BinkProbe","member="+member+" video="+video+" audio="+audio);
        }catch(Exception error){Log.e("PAL4BinkProbe","probe failed",error);}finally{runOnUiThread(this::finish);}
    }).start();}
}

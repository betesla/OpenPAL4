package org.pal4.port;

import android.app.Activity;
import android.os.Bundle;
import android.os.Handler;
import android.util.Log;
import org.json.JSONObject;
import java.io.File;
import java.io.FileInputStream;
import java.io.ByteArrayOutputStream;

public final class AudioMemoryProbe extends Activity {
    private MusicTransport music;
    private SoundTransport sound;
    private byte[] read(String name)throws Exception{
        File file=new File(getExternalFilesDir(null),name);
        try(FileInputStream input=new FileInputStream(file);ByteArrayOutputStream out=new ByteArrayOutputStream()){
            byte[] buffer=new byte[65536];int count;while((count=input.read(buffer))!=-1)out.write(buffer,0,count);return out.toByteArray();
        }
    }
    @Override public void onCreate(Bundle state){super.onCreate(state);try{
        music=new MusicTransport(this,(generation,id,ok,error)->Log.i("PAL4AudioProbe","music result="+ok+" "+error),event->Log.i("PAL4AudioProbe",event.toString()));
        sound=new SoundTransport(this,(generation,id,event,error)->Log.i("PAL4AudioProbe","sound "+event+" "+error),event->Log.i("PAL4AudioProbe",event.toString()));
        music.onResume();sound.onResume();
        JSONObject m=new JSONObject().put("generation",1).put("id",1).put("member","p23.mp3").put("loop",false).put("fade_in_seconds",0).put("fade_out_seconds",0).put("restore_fade_bits",0);
        JSONObject s=new JSONObject().put("generation",1).put("id",2).put("member","WJ001.wav").put("kind","sound_play").put("loops",1);
        music.play(m,true,read("audio-probe-p23.mp3"));sound.execute(s,true,read("PAL4/gamedata/PALSound/WJ001.wav"));
        new Handler().postDelayed(this::finish,6000);
    }catch(Exception error){Log.e("PAL4AudioProbe","probe failed",error);finish();}}
    @Override protected void onDestroy(){if(music!=null)music.release();if(sound!=null)sound.release();super.onDestroy();}
}

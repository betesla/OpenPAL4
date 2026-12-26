package org.pal4.port;

import android.app.Activity;
import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Context;
import android.graphics.Bitmap;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.os.Handler;
import android.os.Looper;
import android.provider.MediaStore;
import android.view.PixelCopy;
import android.view.Surface;
import android.view.View;
import android.widget.Toast;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.OutputStream;

// Copy the SDL surface, without the touch overlay. Encoding never blocks a frame.
final class VirtualPadScreenshot {
    private static boolean busy;
    static void capture(Activity activity, Surface surface) {
        if(busy || surface==null || !surface.isValid())return;
        Context app=activity.getApplicationContext();
        View view=activity.findViewById(android.R.id.content);
        Handler main=new Handler(Looper.getMainLooper());
        busy=true;
        try {
            Bitmap image=Bitmap.createBitmap(view.getWidth(),view.getHeight(),Bitmap.Config.ARGB_8888);
            PixelCopy.request(surface,image,status->{
                if(status!=PixelCopy.SUCCESS){image.recycle();finish(app,"截图失败，请稍后重试");return;}
                new Thread(()->{
                    String result;
                    try { result=write(app,image); }
                    catch(IOException|RuntimeException ex){result="截图保存失败，请检查可用空间";}
                    finally {image.recycle();}
                    String text=result;
                    main.post(()->finish(app,text));
                },"PAL4-screenshot").start();
            },main);
        } catch(RuntimeException|OutOfMemoryError ex){finish(app,"截图失败");}
    }
    private static void finish(Context app,String text){
        busy=false;
        Toast.makeText(app,text,Toast.LENGTH_SHORT).show();
    }
    private static String write(Context app,Bitmap bitmap) throws IOException {
        String name="OpenPAL4-"+System.currentTimeMillis()+".png";
        if(Build.VERSION.SDK_INT<29){
            File dir=app.getExternalFilesDir(Environment.DIRECTORY_PICTURES);
            if(dir==null)throw new IOException();
            File file=new File(dir,name);
            try(OutputStream out=new FileOutputStream(file)){encode(bitmap,out);}
            return "截图已保存到 "+file;
        }
        ContentResolver resolver=app.getContentResolver();
        ContentValues values=new ContentValues();
        values.put(MediaStore.Images.Media.DISPLAY_NAME,name);
        values.put(MediaStore.Images.Media.MIME_TYPE,"image/png");
        values.put(MediaStore.Images.Media.RELATIVE_PATH,"Pictures/OpenPAL4");
        values.put(MediaStore.Images.Media.IS_PENDING,1);
        Uri uri=resolver.insert(MediaStore.Images.Media.EXTERNAL_CONTENT_URI,values);
        if(uri==null)throw new IOException();
        boolean done=false;
        try {
            try(OutputStream out=resolver.openOutputStream(uri)){encode(bitmap,out);}
            values.clear();values.put(MediaStore.Images.Media.IS_PENDING,0);
            if(resolver.update(uri,values,null,null)!=1)throw new IOException();
            done=true;
            return "截图已保存到相册 OpenPAL4";
        } finally {if(!done)resolver.delete(uri,null,null);}
    }
    private static void encode(Bitmap bitmap,OutputStream out)throws IOException {
        if(out==null || !bitmap.compress(Bitmap.CompressFormat.PNG,100,out))throw new IOException();
    }
}

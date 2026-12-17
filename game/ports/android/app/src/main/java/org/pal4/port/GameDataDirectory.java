package org.pal4.port;

import android.content.Context;
import android.os.Environment;
import java.io.File;

/** 每次游戏会话固定一个资源根目录；原生运行时和媒体后端共用。 */
final class GameDataDirectory {
    private GameDataDirectory() {}

    private static String selectedLocation(Context context,String requested) {
        return requested==null
            ?context.getSharedPreferences("game_storage",Context.MODE_PRIVATE).getString("location","internal")
            :requested;
    }

    // Resolve the PAL4 root without creating any gamedata or changing storage preferences.
    static File saveRoot(Context context,String requested) {
        String location=selectedLocation(context,requested);
        if(!"internal".equals(location) && !"sd".equals(location))
            throw new IllegalArgumentException("未知游戏资源位置");
        File base=null;
        if("internal".equals(location))base=context.getExternalFilesDir(null);
        else for(File candidate:context.getExternalFilesDirs(null)) {
            if(candidate!=null && Environment.MEDIA_MOUNTED.equals(Environment.getExternalStorageState(candidate))
                && Environment.isExternalStorageRemovable(candidate)) { base=candidate;break; }
        }
        if(base==null || !Environment.MEDIA_MOUNTED.equals(Environment.getExternalStorageState(base)))
            throw new IllegalStateException("sd".equals(location)?"SD 卡未插入或不可写，请插入 SD 卡或选择内部存储。":"内部存储不可用。");
        return new File(base,"PAL4");
    }

    static File open(Context context,String requested) {
        String location=selectedLocation(context,requested);
        File root=new File(saveRoot(context,location),"gamedata");
        for(File directory:new File[]{root,new File(root.getParentFile(),"save"),new File(root,"Music"),new File(root,"PALWorld"),new File(root,"PALSound")})
            if(!directory.isDirectory() && !directory.mkdirs())throw new IllegalStateException("无法创建资源目录："+directory);
        if(!root.canRead() || !root.canWrite())throw new IllegalStateException("资源目录不可读写："+root);
        if(!context.getSharedPreferences("game_storage",Context.MODE_PRIVATE).edit().putString("location",location).commit())
            throw new IllegalStateException("无法保存资源位置设置");
        return root;
    }
}

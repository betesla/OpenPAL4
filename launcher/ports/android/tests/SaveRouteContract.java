package org.pal4.port;

import java.io.ByteArrayOutputStream;
import java.io.DataOutputStream;
import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Comparator;

/** Pure JVM test of the read-only launcher inventory. Native CRC checks are separate. */
public final class SaveRouteContract {
    private static void check(boolean b) { if (!b) throw new AssertionError("save routing"); }
    private static void le(DataOutputStream o,int n) throws IOException { o.writeInt(Integer.reverseBytes(n)); }
    private static byte[] sample(boolean layered) throws IOException {
        byte[] marker="GA_SERIALIZE_FLAG".getBytes(StandardCharsets.US_ASCII);
        ByteArrayOutputStream bytes=new ByteArrayOutputStream();
        DataOutputStream out=new DataOutputStream(bytes);
        if (layered) {
            out.writeBytes("P4LAY001");
            for(int i=0;i<5;i++){le(out,1);out.writeByte('a');}
            le(out,60+marker.length);
        }
        le(out,0);out.write(new byte[52]);le(out,marker.length);out.write(marker);
        if(layered)out.write(new byte[16]); // not a loadable save, launcher probe only
        return bytes.toByteArray();
    }
    public static void main(String[] args) throws Exception {
        Path root=Files.createTempDirectory("pal4-route-").toRealPath();
        try{
            String a="a".repeat(64),b="b".repeat(64);
            for(String id:new String[]{a,b})Files.createDirectories(root.resolve(".pal4-profiles/"+id+"/save"));
            File original=BackgroundSave.activeRoot(root.toFile(),"");
            File profile=BackgroundSave.activeRoot(root.toFile(),a);
            check(original.equals(root.toFile()) && !original.equals(profile));
            check(!BackgroundSave.available(profile));
            Path file=Files.createDirectories(profile.toPath().resolve(".resume/save")).resolve("0.dat");
            for(boolean layers:new boolean[]{false,true}){
                Files.write(file,sample(layers));
                check(BackgroundSave.available(profile) && !BackgroundSave.available(original));
                check(!BackgroundSave.available(BackgroundSave.activeRoot(original,b)));
            }
            byte[] corrupt=sample(true);corrupt[8]=(byte)255;corrupt[9]=(byte)255;
            Files.write(file,corrupt);check(!BackgroundSave.available(profile));
            for(String key:new String[]{"../save","/save","C".repeat(64),"c".repeat(64)}){
                try {BackgroundSave.activeRoot(original,key);throw new AssertionError(key);}
                catch(IOException expected){}
            }
            System.out.println("PASS campaign location and layered resume probe");
        }finally{
            try(var files=Files.walk(root)){
                for(Path file:files.sorted(Comparator.reverseOrder()).toArray(Path[]::new))Files.delete(file);
            }
        }
    }
}

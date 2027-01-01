package org.pal4.port;

import android.content.Context;
import android.net.Uri;
import android.os.Handler;
import android.os.Looper;
import android.widget.Toast;
import org.json.JSONObject;
import java.io.IOException;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.Executor;

/** All verification and profile changes run on the launcher's serial worker. */
final class ModManagerController {
    static final class Cache { AndroidMods.State mods; ModPresentation catalog; }
    private final Executor worker;
    private final Handler main = new Handler(Looper.getMainLooper());
    private final Context app;
    private final Cache cache;
    private final Runnable choose, chooseProfile, chooseFeed, chooseBlocks, refresh, chooseEngine;
    private final LauncherModSheet sheet;
    private List<AndroidMods.Preview> pending;
    private volatile boolean closed;
    private volatile int generation;
    private AndroidMods.Item repair;
    private AndroidMods.Item documents;
    private final java.util.function.Consumer<String> chooseExport;

    ModManagerController(AndroidLauncherView host, Executor worker, Cache cache, Runnable choose, Runnable chooseProfile,
                         Runnable chooseFeed, Runnable chooseBlocks, Runnable refresh, Runnable chooseEngine,
                         java.util.function.Consumer<String> chooseExport) {
        this.chooseExport=chooseExport;
        this.chooseEngine=chooseEngine;
        this.chooseBlocks=chooseBlocks;
        this.chooseFeed=chooseFeed;
        this.refresh=refresh;
        this.worker=worker; this.app=host.getContext().getApplicationContext();
        this.cache=cache; this.choose=choose; this.chooseProfile=chooseProfile; sheet=new LauncherModSheet(host,this);
    }
    void open() { sheet.open(); load("正在读取 MOD…", "", () -> AndroidMods.initialize(app)); }
    void choose() { choose.run(); }
    void chooseProfile() { chooseProfile.run(); }
    void chooseFeed() { chooseFeed.run(); }
    void chooseEngine() { chooseEngine.run(); }
    void chooseDocuments(AndroidMods.Item item) {
        documents=item;
        chooseExport.accept(item.id+"-"+item.sha256.substring(0,8)+".zip");
    }
    void exportDocuments(Uri target) {
        AndroidMods.Item item=documents;
        documents=null;
        if (target==null) return;
        if (item==null) { sheet.error("请重新选择要导出的资料包。"); return; }
        load("正在验签和导出资料…","资料已导出",()->{
            AndroidMods.exportDocuments(app,item,target);
            return cache.mods;
        });
    }
    void scanUnusedBlocks() {
        final int request=++generation;sheet.busy("正在检查可清理内容…");
        worker.execute(()->{try{JSONObject report=AndroidMods.collectUnusedBlocks(app,true);
            main.post(()->{if(visible() && request==generation)sheet.confirmCollection(report);});
        }catch(IOException | RuntimeException e){String message=reason(e);main.post(()->{if(visible() && request==generation)sheet.error(message);});}});
    }
    void collectUnusedBlocks() {
        final int request=++generation;sheet.busy("正在重新核对并清理…");
        worker.execute(()->{try{JSONObject report=AndroidMods.collectUnusedBlocks(app,false);
            main.post(()->{if(visible() && request==generation){sheet.storageCollected(report);refresh.run();}});
        }catch(IOException | RuntimeException e){String message=reason(e);main.post(()->{if(visible() && request==generation)sheet.error(message);});}});
    }

    void wardrobePreview(String id) {
        final int request=++generation;sheet.busy("正在验证衣柜资源…");
        worker.execute(()->{try {JSONObject result=AndroidMods.wardrobePreview(app,id);
            main.post(()->{if(visible() && request==generation)sheet.wardrobePreview(result);});
        }catch(IOException | RuntimeException e){String message=reason(e);main.post(()->{if(visible() && request==generation)sheet.error(message);});}});
    }
    void wardrobeAuthorize(String id,String actor,String part,String digest,org.json.JSONArray keys) {
        load("正在验证并保存授权…","衣柜选择已保存；场景安全刷新",()->{
            AndroidMods.wardrobeAuthorize(app,id,actor,part,digest,keys);return AndroidMods.status(app);
        });
    }
    void wardrobeRevoke() {
        load("正在撤销衣柜授权…","已撤销；场景安全刷新",()->{
            AndroidMods.wardrobeRevoke(app);return AndroidMods.status(app);
        });
    }
    void storageReport() {
        final int request=++generation;sheet.busy("正在核对内容库…");
        worker.execute(()->{try {JSONObject report=AndroidMods.storageReport(app);
            main.post(()->{if(visible() && request==generation)sheet.storageReport(report);});
        }catch(IOException | RuntimeException e){String detail=reason(e);main.post(()->{if(visible() && request==generation)sheet.error(detail);});}});
    }
    private boolean collectionPicker;
    void chooseCollection(){
        repair=null;
        collectionPicker=true;
        chooseBlocks.run(); // Existing SAF tree contract; no extra permissions.
    }

    private void collection(Uri tree){
        final int request=++generation;
        sheet.busy("正在读取离线移植目录…");
        worker.execute(()->{
            try{
                OfflineCollection source=OfflineCollection.open(app,tree);
                main.post(()->{if(visible() && request==generation)sheet.chooseCollection(source);});
            }catch(IOException|RuntimeException error){
                main.post(()->{if(visible() && request==generation)sheet.error(reason(error));});
            }
        });
    }

    void previewCollection(OfflineCollection source,java.util.Set<String> selected,String signer){
        final int request=++generation;
        sheet.busy("正在核验离线目录与签名…");
        worker.execute(()->{
            List<AndroidMods.Preview> result=new ArrayList<>();
            try {
                long[] last={0};
                java.util.function.Function<String,AndroidStreamStore.Progress> progress=label->(done,total)->{
                    if(closed || generation!=request)throw new IOException("已取消导入。");
                    long now=android.os.SystemClock.elapsedRealtime();
                    if(done==total || now-last[0]>=250){
                        last[0]=now;
                        main.post(()->{if(visible() && generation==request)sheet.progress(label+done+" / "+total);});
                    }
                };
                result.addAll(AndroidMods.previewCollection(app,source,selected,signer,progress.apply("已验签 ")));
                JSONObject budget=AndroidMods.storageEstimate(app,result);
                boolean external=false;
                for(AndroidMods.Preview p:result)if(p.blockCount>0){external=true;break;}
                if(external)AndroidMods.importBlocks(app,result,source.tree,progress.apply("核对外部块 "));
                main.post(()->{
                    if(!visible() || request!=generation){worker.execute(()->result.forEach(AndroidMods::cancel));return;}
                    discard();pending=result;sheet.presentCollection(result,budget);
                });
            }catch(IOException|RuntimeException error){
                result.forEach(AndroidMods::cancel);
                main.post(()->{if(visible() && request==generation)sheet.error(reason(error));});
            }
        });
    }

    void selectBlocks(AndroidMods.Item item) { collectionPicker=false;repair=item; chooseBlocks.run(); }
    void importBlocks(Uri tree) {
        if(collectionPicker){collectionPicker=false;collection(tree);return;}
        AndroidMods.Item installed=repair;
        repair=null;
        List<AndroidMods.Preview> batch=pending;
        if(installed==null && batch==null) { sheet.error("请重新预览要导入的安装包。"); return; }
        final int request=++generation;
        sheet.busy("正在核对外部内容…");
        worker.execute(()->{
            long[] last={0};
            AndroidStreamStore.Progress progress=(done,total)->{
                if(closed || generation!=request)throw new IOException("已取消导入。");
                long now=android.os.SystemClock.elapsedRealtime();
                if(done==total || now-last[0]>=250) {
                    last[0]=now;
                    main.post(()->{ if(visible() && request==generation)sheet.progress("内容块 "+done+" / "+total); });
                }
            };
            try {
                if(installed!=null)cache.mods=AndroidMods.repairBlocks(app,installed,tree,progress);
                else AndroidMods.importBlocks(app,batch,tree,progress);
                ModPresentation.Session session=installed==null?null:ModPresentation.Session.read(new java.io.File(app.getFilesDir(),"mods"));
                main.post(()->{
                    if(!visible() || generation!=request)return;
                    if(installed!=null) {
                        refresh.run();
                        sheet.render(cache.catalog, cache.mods, session);
                    } else sheet.blocksReady();
                    Toast.makeText(app,installed==null?"内容块已核验，请确认安装":"外部内容已核验",Toast.LENGTH_SHORT).show();
                });
            } catch(IOException | RuntimeException error) {
                main.post(()->{if(visible() && request==generation)sheet.error(reason(error));});
            }
        });
    }
    void importProfile(Uri uri) {
        int request=++generation;sheet.busy("正在读取 PC 配置…");
        worker.execute(() -> {
            try (java.io.InputStream in=app.getContentResolver().openInputStream(uri)) {
                if(in==null)throw new IOException("无法读取所选文件");
                java.io.ByteArrayOutputStream output=new java.io.ByteArrayOutputStream();
                byte[] buffer=new byte[8192];int count;
                while((count=in.read(buffer))!=-1){if(output.size()+count>256*1024)throw new IOException("配置超过 256 KiB");output.write(buffer,0,count);}
                String text=java.nio.charset.StandardCharsets.UTF_8.newDecoder()
                    .onMalformedInput(java.nio.charset.CodingErrorAction.REPORT)
                    .onUnmappableCharacter(java.nio.charset.CodingErrorAction.REPORT)
                    .decode(java.nio.ByteBuffer.wrap(output.toByteArray())).toString();
                JSONObject profile=AndroidPlan.parse(text);
                main.post(()->{if(visible() && request==generation)sheet.importedProfile(profile);});
            }catch(IOException | RuntimeException e){main.post(()->{if(visible() && request==generation)sheet.error(reason(e));});}
        });
    }
    boolean visible() { return !closed && sheet.visible(); }
    void close() { closed=true; ++generation; discard(); }
    private void discard() {
        List<AndroidMods.Preview> old=pending; pending=null;
        if(old!=null) worker.execute(() -> old.forEach(AndroidMods::cancel));
    }
    void preview(String packageId, Uri uri) {
        stage("正在验证签名和资源…",items -> items.add(AndroidMods.preview(app,packageId,uri)));
    }
    void fetch(Uri feed, Uri signature) {
        stage("正在验证清单并下载…",items -> {
            if(cache.mods==null) throw new IOException("请先检查本机作者信任表。");
            items.add(AndroidModFeed.fetch(app,feed,signature,cache.mods));
        });
    }
    void importPackages(List<Uri> files) {
        stage("正在验证 "+files.size()+" 个安装包…",items -> {
            if(files.isEmpty() || files.size()>AndroidMods.MAX_BATCH)
                throw new IOException("每次请选择 1 至 "+AndroidMods.MAX_BATCH+" 个包。");
            long bytes=0;
            java.util.HashSet<String> ids=new java.util.HashSet<>();
            for(Uri uri:files) {
                if(uri==null) throw new IOException("无效的文件选择。");
                AndroidMods.Preview item=AndroidMods.preview(app,null,uri);
                items.add(item);
                if(!ids.add(item.id))throw new IOException("同批次有重复包："+item.id);
                if((bytes+=item.size)>AndroidMods.MAX_BATCH_BYTES)throw new IOException("安装总大小超过 256 MiB。");
            }
        });
    }
    private interface Stage { void run(List<AndroidMods.Preview> items) throws IOException; }
    private void stage(String title, Stage op) {
        int request=++generation;
        sheet.busy(title);
        worker.execute(() -> {
            List<AndroidMods.Preview> result=new ArrayList<>();
            try {
                op.run(result);
                JSONObject budget=AndroidMods.storageEstimate(app,result);
                main.post(() -> {
                    if(!visible() || request!=generation) { worker.execute(() -> result.forEach(AndroidMods::cancel)); return; }
                    discard(); pending=result; sheet.present(result);sheet.setBudget(budget);
                });
            } catch(IOException | RuntimeException e) {
                result.forEach(AndroidMods::cancel);
                main.post(() -> { if(visible() && request==generation) sheet.error(reason(e)); });
            }
        });
    }
    void cancelPreview() { discard(); sheet.cancelPreview(); }
    void applyPreview() {
        List<AndroidMods.Preview> value=pending; if(value==null)return;
        pending=null; load("正在安装…","安装完成，新包默认不启用",() -> AndroidMods.confirmBatch(app,value));
    }
    void toggle(String id,boolean value) {
        load("正在检查配置…",value ? "已启用" : "已停用",
            () -> AndroidMods.setEnabled(app,id,value));
    }
    void verify() { load("正在重新验证…","检查完成",() -> AndroidMods.status(app)); }
    void remove(String id) { load("正在卸载…","已卸载，独立存档已保留",() -> AndroidMods.uninstall(app,id)); }
    private static byte[] fetchHttps(String address,int limit) throws IOException {
        java.net.URL url=new java.net.URL(address);
        if(!"https".equalsIgnoreCase(url.getProtocol()) || url.getUserInfo()!=null || url.getRef()!=null || url.getHost().isEmpty())throw new IOException("仅接受 HTTPS 地址。");
        javax.net.ssl.HttpsURLConnection connection=(javax.net.ssl.HttpsURLConnection)url.openConnection();
        connection.setInstanceFollowRedirects(false);connection.setConnectTimeout(15000);connection.setReadTimeout(30000);
        try {
            if(connection.getResponseCode()!=200)throw new IOException("下载失败，请稍后重试。");
            try(java.io.InputStream in=connection.getInputStream();java.io.ByteArrayOutputStream out=new java.io.ByteArrayOutputStream()){
                byte[] buffer=new byte[8192];int n,total=0;while((n=in.read(buffer))!=-1){total+=n;if(total>limit)throw new IOException("下载内容超过限制。");out.write(buffer,0,n);}return out.toByteArray();
            }
        } finally {connection.disconnect();}
    }
    void importSignedPreviewBlocks(AndroidMods.Preview item,String indexUrl,String signatureUrl) {
        final List<AndroidMods.Preview> batch=pending;if(batch==null){sheet.error("安装预览已失效。");return;}
        final int request=++generation;sheet.busy("正在验证签名索引并修复块…");
        worker.execute(()->{
            try {
                byte[] raw=fetchHttps(indexUrl,1024*1024),signature=fetchHttps(signatureUrl,256);
                String sig;if(signature.length==64){StringBuilder hex=new StringBuilder(128);for(byte b:signature)hex.append(String.format(java.util.Locale.ROOT,"%02x",b&255));sig=hex.toString();}
                else sig=new String(signature,java.nio.charset.StandardCharsets.US_ASCII).trim();
                if(!sig.matches("[0-9a-f]{128}"))throw new IOException("索引签名格式无效。");
                boolean ready=AndroidMods.importSignedPreviewBlocks(app,batch,item,raw,sig,(done,total)->{if(closed || request!=generation)throw new IOException("已取消导入。");});
                main.post(()->{if(visible() && request==generation){if(ready)sheet.blocksReady();else sheet.error("此包已修复，请继续补齐其他包的内容块。");}});
            }catch(IOException | RuntimeException e){String reason=reason(e);main.post(()->{if(visible() && request==generation)sheet.error(reason);});}
        });
    }
    void importSignedBlocks(AndroidMods.Item item,String indexUrl,String signatureUrl) {
        load("正在验证签名索引并修复块…","内容块已修复",() -> {
            byte[] raw=fetchHttps(indexUrl,1024*1024),signature=fetchHttps(signatureUrl,256);
            String sig;
            if(signature.length==64){StringBuilder hex=new StringBuilder(128);for(byte b:signature)hex.append(String.format(java.util.Locale.ROOT,"%02x",b&255));sig=hex.toString();}
            else sig=new String(signature,java.nio.charset.StandardCharsets.US_ASCII).trim();
            if(!sig.matches("[0-9a-f]{128}"))throw new IOException("索引签名格式无效。");
            return AndroidMods.importSignedBlocks(app,item.id,raw,sig,(done,total)->{});
        });
    }
    void rollback(String id) { load("正在验证并切换版本…","版本已切换",() -> AndroidMods.rollback(app,id)); }
    void archiveLiveSettings(String revision) { load("正在保留旧提案…","旧提案已归档",() -> AndroidMods.archiveLiveSettings(app,revision)); }
    void applyLiveSettings(String revision) { load("正在验证游戏设置…","游戏设置已合并",() -> AndroidMods.applyLiveSettings(app,revision)); }
    void rollbackProfile() { load("正在检查旧配置…","配置已回退",() -> AndroidMods.rollbackProfile(app)); }
    void trust(String id,String key) { load("正在保存作者信任…","作者信任已保存",() -> AndroidMods.trust(app,id,key)); }
    void apply(JSONObject profile) { load("正在检查选择…","配置已应用",() -> AndroidMods.apply(app,profile)); }
    private interface Change { AndroidMods.State run() throws IOException; }
    private static String reason(Exception e) { return e.getMessage()==null ? "请检查文件和可用空间。" : e.getMessage(); }
    private void load(String title,String done,Change op) {
        int request=++generation; sheet.busy(title);
        worker.execute(() -> {
            if(cache.catalog==null)cache.catalog=new ModPresentation(app);
            String failure=null; AndroidPlan.Conflict conflict=null;
            try { cache.mods=op.run(); }
            catch(AndroidPlan.Conflict e) { conflict=e; }
            catch(IOException | RuntimeException e) { failure=reason(e); }
            if(conflict!=null && conflict.observed!=null) cache.mods=conflict.observed;
            else if(failure!=null || conflict!=null)try { cache.mods=AndroidMods.status(app); }
                catch(IOException | RuntimeException ignored) { cache.mods=null; }
            String error=failure; AndroidPlan.Conflict decision=conflict;
            AndroidMods.State result=cache.mods;
            ModPresentation.Session session=ModPresentation.Session.read(new java.io.File(app.getFilesDir(),"mods"));
            main.post(() -> {
                refresh.run();
                if(!visible() || request!=generation)return;
                sheet.render(cache.catalog,result,session);
                if(decision!=null)sheet.conflict(decision);
                else if(error!=null)sheet.error(error);
                else if(!done.isEmpty())Toast.makeText(app,done,Toast.LENGTH_SHORT).show();
            });
        });
    }
}

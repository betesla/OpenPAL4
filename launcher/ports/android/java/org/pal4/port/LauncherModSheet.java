package org.pal4.port;

import android.app.AlertDialog;
import android.graphics.drawable.ColorDrawable;
import android.text.InputType;
import android.view.KeyEvent;
import android.view.View;
import android.view.Window;
import android.widget.*;
import java.util.ArrayList;
import java.util.List;
import java.util.Map;
import org.json.JSONObject;
import org.json.JSONArray;
import org.json.JSONException;
import java.util.TreeMap;
import java.util.TreeSet;
import java.util.Collections;
import static android.view.ViewGroup.LayoutParams.MATCH_PARENT;
import static android.view.ViewGroup.LayoutParams.WRAP_CONTENT;

/** Searchable local package catalogue; launching belongs to a separate sheet. */
final class LauncherModSheet extends ModControls {
    private enum Page { INSTALLED, CATALOG, DETAIL, REVIEW, COVERAGE }
    private Page page=Page.INSTALLED, previous=Page.INSTALLED;
    private final AlertDialog dialog;
    private final ModManagerController controller;
    private final LinearLayout screen;
    private final FrameLayout root;
    private AndroidMods.State state;
    private List<AndroidMods.Preview> candidates;
    private ModPresentation catalog;
    private ModPresentation.Session session;
    private String selected;
    private boolean waiting;
    private TextView progressLabel;
    private boolean importedBlocks;
    private JSONObject storageBudget;
    private ModIndexView index;
    private final ModIndexView.Position installedPosition=new ModIndexView.Position(), catalogPosition=new ModIndexView.Position();

    LauncherModSheet(AndroidLauncherView host,ModManagerController controller) {
        super(host);this.controller=controller;
        screen=line(false);screen.setBackgroundColor(bg);
        root=new FrameLayout(context);root.addView(screen,new FrameLayout.LayoutParams(MATCH_PARENT,MATCH_PARENT));
        dialog=new AlertDialog.Builder(context,android.R.style.Theme_Material_Dialog_Alert).create();
        dialog.setCanceledOnTouchOutside(false);
        dialog.setOnKeyListener((d,key,event) -> {if(key!=KeyEvent.KEYCODE_BACK)return false;
            if(event.getAction()==KeyEvent.ACTION_UP)back();return true;});
    }
    void open(){host.showDialog(dialog,controller::close);Window w=dialog.getWindow();if(w==null)return;
        w.setBackgroundDrawable(new ColorDrawable(bg));w.setContentView(root);w.setLayout(MATCH_PARENT,MATCH_PARENT);
        screen.setOnApplyWindowInsetsListener((v,insets)->{if(android.os.Build.VERSION.SDK_INT>=28 && insets.getDisplayCutout()!=null){
            android.view.DisplayCutout c=insets.getDisplayCutout();v.setPadding(c.getSafeInsetLeft(),c.getSafeInsetTop(),c.getSafeInsetRight(),c.getSafeInsetBottom());
        }else v.setPadding(0,0,0,0);return insets;});screen.requestApplyInsets();AndroidLauncherView.hideSystemBars(w);}
    boolean visible(){return dialog.isShowing();}
    private void back(){if(waiting){dialog.dismiss();return;}if(page==Page.REVIEW)controller.cancelPreview();
        else if(page==Page.DETAIL)show(previous==Page.CATALOG?Page.CATALOG:Page.INSTALLED);else dialog.dismiss();}
    void busy(String label){waiting=true;endProgress();screen.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO_HIDE_DESCENDANTS);
        LinearLayout box=line(false);box.setBackgroundColor((bg&0xffffff)|0xda000000);box.setClickable(true);box.setGravity(android.view.Gravity.CENTER);
        progressLabel=text(label,16,ink,false);
        put(box,new ProgressBar(context),32,32,0,0);fit(box,progressLabel,12);root.addView(box,new FrameLayout.LayoutParams(MATCH_PARENT,MATCH_PARENT));}
    void progress(String value){if(waiting && progressLabel!=null)progressLabel.setText(value);}
    void blocksReady(){importedBlocks=true;show(Page.REVIEW);}
    private void endProgress(){if(root.getChildCount()>1)root.removeViewAt(1);screen.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_AUTO);}
    void present(List<AndroidMods.Preview> value){importedBlocks=false;storageBudget=null;candidates=value;previous=page;show(Page.REVIEW);}
    void setBudget(JSONObject value){storageBudget=value;if(page==Page.REVIEW)show(Page.REVIEW);}
    void cancelPreview(){candidates=null;show(previous);}
    void render(ModPresentation catalog,AndroidMods.State state,ModPresentation.Session session){this.catalog=catalog;this.state=state;this.session=session;
        candidates=null;if(page==Page.REVIEW)page=previous;show(page);}
    void error(String message){if(waiting)show(page);AlertDialog d=new AlertDialog.Builder(context).setTitle("操作未完成").setMessage(message).setPositiveButton("知道了",null).create();host.showDialog(d,null);}
    void conflict(AndroidPlan.Conflict conflict){
        if(conflict.labels==null || conflict.profiles==null || conflict.labels.length==0 || conflict.labels.length!=conflict.profiles.length){error(conflict.message);return;}
        ScrollView scroll=new ScrollView(context);
        LinearLayout body=line(false);
        body.setPadding(dp(16),dp(4),dp(16),dp(8));scroll.addView(body);
        add(body,text(conflict.message,14,ink,false),0);
        add(body,text("取消不更改配置。全部检查通过后生效；可在「来源诊断」回退配置。",13,muted,false),6);
        RadioGroup choices=new RadioGroup(context);
        choices.setOrientation(RadioGroup.VERTICAL);
        for(String label:conflict.labels){
            RadioButton option=new RadioButton(context);
            option.setId(View.generateViewId());
            option.setText(label);option.setTextSize(14);option.setTextColor(ink);
            option.setMinHeight(dp(48));option.setSingleLine(false);
            choices.addView(option,new RadioGroup.LayoutParams(MATCH_PARENT,WRAP_CONTENT));
        }
        add(body,choices,6);
        AlertDialog dialog=new AlertDialog.Builder(context).setTitle(conflict.title).setView(scroll)
            .setNegativeButton("取消",null).setPositiveButton("验证并应用",null).create();
        host.showDialog(dialog,null);
        Button apply=dialog.getButton(AlertDialog.BUTTON_POSITIVE);
        apply.setEnabled(false);
        choices.setOnCheckedChangeListener((view,id)->apply.setEnabled(id!=View.NO_ID));
        apply.setOnClickListener(v->{
            int index=choices.indexOfChild(choices.findViewById(choices.getCheckedRadioButtonId()));
            if(index<0||index>=conflict.profiles.length)return;
            dialog.dismiss();
            controller.apply(conflict.profiles[index]);
        });
    }
    private void show(Page next){waiting=false;endProgress();if(index!=null){index.remember();index=null;
        context.getSystemService(android.view.inputmethod.InputMethodManager.class).hideSoftInputFromWindow(screen.getWindowToken(),0);}
        page=next;screen.removeAllViews();LinearLayout bar=line(true);bar.setBackgroundColor(rail);bar.setPadding(dp(4),0,dp(9),0);
        TextView back=command("",false,this::back);back.setBackground(null);back.setContentDescription("返回");icon(back,"back");fit(bar,back,0);
        if(page==Page.INSTALLED || page==Page.CATALOG || page==Page.COVERAGE){
            if(!compact)fit(bar,text("MOD 管理",18,ink,true),0);put(bar,new View(context),0,1,1,0);
            tab(bar,Page.INSTALLED,"已安装");tab(bar,Page.CATALOG,"内置目录");tab(bar,Page.COVERAGE,"来源诊断");put(bar,new View(context),0,1,1,0);
        }else share(bar,text(page==Page.REVIEW?"确认安装":"包详情",18,ink,true),4);
        if(page!=Page.REVIEW){fit(bar,command("信任作者",false,this::trust),0);fit(bar,command("导入",false,this::imports),4);}
        add(screen,bar,0);View divider=new View(context);divider.setBackgroundColor(edge);put(screen,divider,MATCH_PARENT,1,0,0);
        if(page==Page.INSTALLED || page==Page.CATALOG){
            if(state==null){add(screen,text("状态未知，请重新检查。",16,danger,false),16);fit(screen,command("重新检查",false,controller::verify),8);return;}
            boolean store=page==Page.CATALOG;Map<String,AndroidMods.Item> items=store?state.catalog:state.installed;
            List<ModIndexView.Row> rows=new ArrayList<>();
            for(AndroidMods.Item item:items.values()){
                AndroidMods.Item installed=state.installed.get(item.id);
                JSONObject work=store || !item.verified ? null : item.manifest.optJSONObject("work");
                long size=item.size;
                if(work!=null){
                    JSONArray parts=work.optJSONArray("members");
                    boolean complete=parts!=null;
                    long total=0;
                    for(int i=0;complete && i<parts.length();i++){
                        AndroidMods.Item part=items.get(parts.optString(i));
                        complete=part!=null && part.verified && part.key.equals(item.key) &&
                            part.version.equals(item.version) && part.enabled==item.enabled &&
                            work.optString("id").equals(part.manifest.optJSONObject("work")==null?"":
                                part.manifest.optJSONObject("work").optString("id"));
                        if(complete)total+=part.size;
                    }
                    if(!complete)work=null;
                    else if(!item.id.equals(parts.optString(0)))continue;
                    else size=total;
                }
                boolean active=installed!=null && installed.enabled;
                ModIndexView.Status status=installed==null?ModIndexView.Status.AVAILABLE:!installed.verified?ModIndexView.Status.BROKEN:
                    active?ModIndexView.Status.ENABLED:ModIndexView.Status.DISABLED;
                String name=item.name+(item.system?"  ·  系统基础包":"");
                if(work!=null)name=work.optString("name")+" · "+work.optJSONArray("members").length()+" 分片";
                AndroidMods.Item bundled=state.catalog.get(item.id);
                if(installed!=null && bundled!=null && !installed.sha256.equals(bundled.sha256)) {
                    String notice=AndroidMods.bundledBaseUpdate(installed,bundled);
                    name+="  ·  "+(notice.isEmpty()?"内置版本不同":notice);
                }
                rows.add(new ModIndexView.Row(item.id,name,item.version,item.source,ModPresentation.volume(size),
                    catalog!=null?catalog.ownerPreview(item.id):null,status,active,
                    ()->{selected=item.id;previous=store?Page.CATALOG:Page.INSTALLED;show(Page.DETAIL);},
                    installed==null || item.system || isBase(item)?null:value->controller.toggle(item.id,value)));
            }
            index=new ModIndexView(host,rows,store?catalogPosition:installedPosition,store);put(screen,index.view(),MATCH_PARENT,0,1,0);return;
        }
        ScrollView scroll=new ScrollView(context);LinearLayout body=line(false);body.setPadding(dp(16),dp(12),dp(16),dp(10));
        scroll.addView(body,new ScrollView.LayoutParams(MATCH_PARENT,WRAP_CONTENT));put(screen,scroll,MATCH_PARENT,0,1,0);
        if(page==Page.DETAIL)detail(body);else if(page==Page.REVIEW)review(body);else if(page==Page.COVERAGE)coverage(body);
    }
    private void tab(LinearLayout bar,Page dest,String title){TextView v=command(title,false,()->show(dest));v.setTextColor(page==dest?gold:muted);v.setBackground(surface(page==dest?accentPanel:rail,0,0));fit(bar,v,2);}
    private void pair(LinearLayout body,String key,String value){LinearLayout row=line(true);put(row,text(key,14,muted,false),100,WRAP_CONTENT,0,0);
        TextView v=text(value==null?"未知":value,14,ink,false);v.setTextIsSelectable(true);share(row,v,8);add(body,row,7);}
    private void confirm(String title,String message,Runnable action){AlertDialog d=new AlertDialog.Builder(context).setTitle(title).setMessage(message)
        .setNegativeButton("取消",null).setPositiveButton("确认",(v,i)->action.run()).create();host.showDialog(d,null);}
    private boolean isBase(AndroidMods.Item item){return item.manifest!=null && "base".equals(item.manifest.optString("role"));}
    private void detail(LinearLayout body){
        if(state==null || selected==null){add(body,text("状态未知",16,danger,false),0);return;}
        AndroidMods.Item installed=state.installed.get(selected),item=installed!=null?installed:state.catalog.get(selected);
        if(item==null){add(body,text("此包已不存在。",16,muted,false),0);return;}
        JSONObject work=item.manifest.optJSONObject("work");
        add(body,text((work==null?item.name:work.optString("name"))+(item.system?"  ·  系统基础包":""),20,ink,true),0);
        if(work!=null){
            pair(body,"作品",work.optString("id"));
            pair(body,"整组管理","启停、回退和卸载同时作用于全部分片。");
            JSONArray parts=work.optJSONArray("members");
            for(int i=0;parts!=null && i<parts.length();i++){
                AndroidMods.Item child=state.installed.get(parts.optString(i));
                pair(body,"分片 "+(i+1),parts.optString(i)+(child==null?" · 缺失":" · "+ModPresentation.volume(child.size)));
            }
            if(item.enabled && work.optJSONArray("families").length()>0)
                fit(body,command("使用这套作品的全部资源族",false,()->{
                    try {
                        JSONObject next=profileCopy();
                        AndroidPlan.chooseFamilies(next,AndroidPlan.workFamilies(work,state.installed));
                        controller.apply(next);
                    } catch(Exception e){error(e.getMessage());}
                }),10);
        }
        add(body,text(item.description==null?"":item.description,14,muted,false),6);
        pair(body,"包标识",item.id);pair(body,"作者",item.author);pair(body,"版本",item.version);pair(body,"来源",item.source);
        pair(body,"公钥指纹",item.fingerprint);pair(body,"摘要",item.sha256);
        JSONObject origin=item.manifest.optJSONObject("origin");
        if(item.verified && origin!=null){
            pair(body,"原作",origin.optString("name")+" · "+origin.optString("author")+" "+origin.optString("version"));
            pair(body,"原作摘要",origin.optString("sha256"));
            pair(body,"来源标识",origin.optString("sourceKey"));
        }

        if(installed!=null)pair(body,"资源",String.valueOf(item.resources));
        if(installed==null){fit(body,command("安装内置版本",true,()->controller.preview(item.id,null)),12);return;}
        pair(body,"验证状态",installed.diagnostic);
        AndroidMods.Item bundled=state.catalog.get(item.id);
        if(bundled!=null && (!installed.verified || !installed.sha256.equals(bundled.sha256))){
            pair(body,"内置版本",bundled.version);
            pair(body,"内置摘要",bundled.sha256);
            String notice=AndroidMods.bundledBaseUpdate(installed,bundled);
            if(installed.system) {
                pair(body,"更新检查",notice);
                if("发现新版内置基础包".equals(notice))
                    fit(body,command("预览基础包升级",true,()->confirm("升级基础包？",
                        "当前 "+installed.version+" → "+bundled.version+"。将验证签名和完整配置，保留旧版供回退；不会修改存档。",
                        ()->controller.preview(item.id,null))),10);
            } else fit(body,command("预览并切换到内置版本",true,()->controller.preview(item.id,null)),10);
        }
        if(installed.blockCount>0) {
            blocks(body,installed);
            fit(body,command("从目录补齐或修复内容",false,()->controller.selectBlocks(installed)),8);
            fit(body,command("从签名索引下载或修复",false,()->signedBlockIndex(installed)),8);
        }
        if(installed.verified){
            JSONObject resources=installed.manifest.optJSONObject("resources");
            if(resources!=null && resources.has("docs/"+installed.id+"/index.json"))
                fit(body,command("导出资料 ZIP",true,()->controller.chooseDocuments(installed)),10);
            fit(body,command("预览此包的衣柜资源",false,()->controller.wardrobePreview(installed.id)),10);
            fit(body,command("撤销衣柜选择",false,()->confirm("撤销衣柜授权？","将清空全部衣柜收藏和选择，恢复原外观。不卸载包或修改存档。",controller::wardrobeRevoke)),6);
        }
        JSONObject specs=installed.manifest.optJSONObject("settings");
        if(specs!=null && specs.length()>0)
            fit(body,command("调整 MOD 设置",false,()->chooseSetting(installed)),10);
        if(isBase(installed)){
            String current=state.profile==null?"":state.profile.optString("base");
            if(current.equals(item.id)) add(body,text("当前世界",14,good,true),8);
            else fit(body,command("切换到此世界",true,()->confirm("切换世界？","将停用当前扩展，可通过回退配置返回。",()->{
                JSONObject profile=new JSONObject();try{profile.put("base",item.id);profile.put("enabled",new org.json.JSONArray());}
                catch(org.json.JSONException e){error("无法创建配置");return;}controller.apply(profile);
            })),10);
        }
        LinearLayout actions=line(true);share(actions,command("重新验证",false,controller::verify),0);
        if(!installed.system){share(actions,command(work==null?"卸载":"整组卸载",false,()->confirm("卸载 "+(work==null?item.name:work.optString("name"))+"？","保留独立存档。",()->controller.remove(item.id))),8);
        }
        if(installed.canRollback)share(actions,command("回退至 "+installed.rollbackVersion,false,()->confirm("回退版本？","将重新验证签名。",()->controller.rollback(item.id))),8);
        add(body,actions,12);
    }
    void wardrobePreview(JSONObject preview) {
        if(waiting)show(page);
        JSONObject groups=preview.optJSONObject("groups");
        ArrayList<String> actors=new ArrayList<>();
        if(groups!=null){java.util.Iterator<String> it=groups.keys();while(it.hasNext())actors.add(it.next());}
        java.util.Collections.sort(actors);
        if(actors.isEmpty()){error("此包没有可授权的角色资源。");return;}
        String[] labels=new String[actors.size()];
        for(int i=0;i<actors.size();i++)labels[i]="角色 "+actors.get(i)+" · "+groups.optJSONArray(actors.get(i)).length()+" 个资源";
        AlertDialog choose=new AlertDialog.Builder(context).setTitle("衣柜资源预览")
            .setItems(labels,(d,index)->{
                String actor=actors.get(index);JSONArray list=groups.optJSONArray(actor);
                String[] names=new String[list.length()];boolean[] checked=new boolean[list.length()];
                for(int j=0;j<list.length();j++){names[j]=list.optString(j);checked[j]=true;}
                AlertDialog resources=new AlertDialog.Builder(context).setTitle("选择角色 "+actor+" 的资源")
                    .setMultiChoiceItems(names,checked,(dialog,which,on)->checked[which]=on)
                    .setNegativeButton("取消",null).setPositiveButton("下一步",(dialog,which)->{
                        JSONArray selected=new JSONArray();for(int j=0;j<names.length;j++)if(checked[j])selected.put(names[j]);
                        if(selected.length()==0){error("请选择至少一个资源。");return;}
                        android.widget.EditText part=new android.widget.EditText(context);part.setSingleLine(true);part.setText("body");
                        AlertDialog approve=new AlertDialog.Builder(context).setTitle("授权部位")
                            .setMessage("输入部位标识。将穿戴并收藏 "+selected.length()+" 个已签名资源。主模型与贴图可在游戏内反复试穿，不启用包内代码。")
                            .setView(part).setNegativeButton("取消",null)
                            .setPositiveButton("授权",(d2,w2)->controller.wardrobeAuthorize(preview.optString("package"),actor,
                                part.getText().toString().trim(),preview.optString("digest"),selected)).create();host.showDialog(approve,null);
                    }).create();host.showDialog(resources,null);
            }).setNegativeButton("取消",null).create();host.showDialog(choose,null);
    }
    void chooseCollection(OfflineCollection source){
        show(page);
        if(state==null){error("请先检查已安装列表");return;}
        List<String> ids=new ArrayList<>(source.rows.keySet());
        String[] labels=new String[ids.size()];
        for(int i=0;i<labels.length;++i){
            String name=ids.get(i);
            labels[i]=(state.installed.containsKey(name)?"[已装] ":"")+source.label(name);
        }
        TreeSet<String> selectedIds=new TreeSet<>();
        AlertDialog list=new AlertDialog.Builder(context)
            .setTitle("离线移植目录 · 待验签，可多选")
            .setMultiChoiceItems(labels,null,(d,index,checked)->{
                if(checked)selectedIds.add(ids.get(index));else selectedIds.remove(ids.get(index));
            }).setNeutralButton("全选",null).setNegativeButton("取消",null).setPositiveButton("检查前置",null).create();
        host.showDialog(list,null);
        list.getButton(AlertDialog.BUTTON_NEUTRAL).setOnClickListener(v->{
            boolean addAll=selectedIds.size()!=ids.size();
            selectedIds.clear();if(addAll)selectedIds.addAll(ids);
            for(int i=0;i<ids.size();++i)list.getListView().setItemChecked(i,addAll);
            list.getButton(AlertDialog.BUTTON_NEUTRAL).setText(addAll?"清空":"全选");
        });
        list.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v->{
            try{
                java.util.Set<String> batch=OfflineCollection.select(source.rows,selectedIds,state.installed.keySet());
                TreeSet<String> extra=new TreeSet<>(batch);extra.removeAll(selectedIds);
                EditText signer=new EditText(context);signer.setSingleLine();
                signer.setInputType(InputType.TYPE_CLASS_TEXT|InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
                signer.setHint("独立核对的移植签名公钥（64 位十六进制）");
                AlertDialog approval=new AlertDialog.Builder(context).setTitle("核对移植者公钥")
                    .setMessage(OfflineCollection.CREDIT+"\n本批 "+batch.size()+" 个包，自动加入前置："+extra+
                        "\n请从该目录以外获取公钥。先验签、按需缓存同目录 store 的内容块，最后确认才记录这些 ID 的信任。")
                    .setView(signer).setNegativeButton("返回",null).setPositiveButton("开始验签",null).create();
                host.showDialog(approval,null);
                approval.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(button->{
                    String key=signer.getText().toString().trim().toLowerCase(java.util.Locale.ROOT);
                    if(!key.matches("[0-9a-f]{64}")){signer.setError("请输入完整的公钥");return;}
                    for(String name:batch)if(!key.equals(source.rows.get(name).optString("key"))){
                        signer.setError("公钥与 "+name+" 不一致，请按签名者分批选择");return;
                    }
                    approval.dismiss();list.dismiss();controller.previewCollection(source,batch,key);
                });
            }catch(java.io.IOException|JSONException failure){error(failure.getMessage());}
        });
    }

    void presentCollection(List<AndroidMods.Preview> value,JSONObject budget){
        importedBlocks=true;storageBudget=budget;candidates=value;previous=page;show(Page.REVIEW);
    }

    private void reviewCollection(LinearLayout body) {
        AndroidMods.Preview first=candidates.get(0);
        add(body,text(OfflineCollection.CREDIT+" · "+candidates.size()+" 个包已验签，外部块已核对。",16,ink,true),0);
        pair(body,"公钥指纹",first.fingerprint);
        if(storageBudget!=null)pair(body,"本次缺少的内容块",ModPresentation.volume(storageBudget.optLong("blockMissingBytes")));
        add(body,text("确认后只信任本批 ID，新包默认停用，已有包更新保留开关。互斥方案请分别启用。",14,muted,false),10);
        LinearLayout actions=line(true);
        share(actions,command("取消",false,controller::cancelPreview),0);
        share(actions,command("确认安装",true,controller::applyPreview),8);add(body,actions,10);
        StringBuilder summary=new StringBuilder();
        for(AndroidMods.Preview item:candidates)
            summary.append(item.credit).append(" · ").append(item.id).append(" · ").append(item.blockCount).append(" 块\n");
        add(body,text(summary.toString(),14,ink,false),10);
    }

    private void imports() {
        AlertDialog picker=new AlertDialog.Builder(context).setTitle("导入")
            .setItems(new String[]{"本地 .p4mod 包（可多选）","PC 配置文件","签名更新 · 先选清单，再选签名","离线移植目录（可多选，自动带前置）"},
                (dialog,index)->{if(index==0)controller.choose();else if(index==1)controller.chooseProfile();else if(index==2)controller.chooseFeed();else controller.chooseCollection();})
            .setNegativeButton("取消",null).create();
        host.showDialog(picker,null);
    }
    private void blocks(LinearLayout body,AndroidMods.Info item) {
        pair(body,"外部内容",item.blockCount+" 块 · "+ModPresentation.volume(item.blockBytes));
    }
    private void review(LinearLayout body){if(candidates==null){add(body,text("没有待确认的包",16,muted,false),0);return;}
        if(!candidates.isEmpty() && candidates.get(0).collection){reviewCollection(body);return;}
        boolean external=false, missing=false;
        for(AndroidMods.Preview candidate:candidates){
        add(body,text(candidate.name+"  " + candidate.version,20,ink,true),0);pair(body,"包标识",candidate.id);pair(body,"作者",candidate.author);
        pair(body,"来源",candidate.source);pair(body,"公钥指纹",candidate.fingerprint);pair(body,"摘要",candidate.sha256);
        if(candidate.blockCount>0){
            external=true;blocks(body,candidate);
            fit(body,command("从签名索引获取此包内容",false,()->signedBlockIndex(candidate)),4);
            if(!importedBlocks && candidate.blockIssue!=null){
                missing=true;add(body,text(candidate.blockIssue,14,danger,false),8);
            }
        }
        }
        if(external){
            add(body,text(importedBlocks?"内容块已核验，确认后发布安装。":"请选择随包提供的 store 目录。已缓存的内容会复用；缺块时不会安装。",14,muted,false),10);
            fit(body,command("选择内容目录",false,()->controller.selectBlocks(null)),6);
        }
        if(storageBudget!=null){
            String note="预计额外空间 "+ModPresentation.volume(storageBudget.optLong("conservativeAdditionalBytes"))+
                "，可用 "+ModPresentation.volume(storageBudget.optLong("freeBytes"))+"；估算不预留空间。";
            add(body,text(note,14,storageBudget.optBoolean("fits")?muted:danger,false),8);
        }
        add(body,text(candidates.size()+" 个包已验签；新包默认停用，升级保留开关。",14,muted,false),10);
        TextView install=command("确认安装",true,controller::applyPreview);
        install.setEnabled(!missing);install.setAlpha(missing?0.45f:1f);
        LinearLayout actions=line(true);share(actions,command("取消",false,controller::cancelPreview),0);share(actions,install,8);add(body,actions,10);
    }
    private void signedBlockIndex(AndroidMods.Info item){
        android.widget.EditText address=new android.widget.EditText(context);
        address.setSingleLine(true);address.setHint("https://…/blocks.json");
        AlertDialog input=new AlertDialog.Builder(context).setTitle("签名内容块索引")
            .setMessage("输入 HTTPS 索引地址；同时读取同地址加 .sig 的签名。仅接受此包已信任作者的签名，下载前会校验与包的块清单一致。")
            .setView(address).setNegativeButton("取消",null).setPositiveButton("验证并下载",(dialog,which)->{
                String url=address.getText().toString().trim();if(url.isEmpty()){error("请输入索引地址。");return;}
                if(item instanceof AndroidMods.Preview)controller.importSignedPreviewBlocks((AndroidMods.Preview)item,url,url+".sig");
                else controller.importSignedBlocks((AndroidMods.Item)item,url,url+".sig");
            }).create();
        host.showDialog(input,null);
    }
    void confirmCollection(JSONObject report){
        if(waiting)show(page);JSONArray files=report.optJSONArray("files");int count=files==null?0:files.length();
        AlertDialog popup=new AlertDialog.Builder(context).setTitle("清理未引用的内容块")
            .setMessage("可清理 "+count+" 块，约 "+ModPresentation.volume(report.optLong("bytes"))+"。不会删除包、存档、试玩分支或仍有引用的块；确认时会重新检查。")
            .setNegativeButton("取消",null).setPositiveButton("清理",(d,w)->controller.collectUnusedBlocks()).create();host.showDialog(popup,null);
    }
    void storageCollected(JSONObject report){
        if(waiting)show(page);JSONArray files=report.optJSONArray("files");
        AlertDialog popup=new AlertDialog.Builder(context).setTitle("清理完成").setMessage("已清理 "+(files==null?0:files.length())+" 块。原包和存档未修改。")
            .setPositiveButton("知道了",null).create();host.showDialog(popup,null);
    }
    void storageReport(JSONObject report){
        if(waiting)show(page);
        JSONObject archives=report.optJSONObject("archives"),blocks=report.optJSONObject("blocks");
        JSONArray errors=report.optJSONArray("errors");long bytes=0;int missing=0;
        if(blocks!=null)for(java.util.Iterator<String> it=blocks.keys();it.hasNext();){JSONObject row=blocks.optJSONObject(it.next());if(row!=null){bytes+=row.optLong("bytes");if(!"present-unverified".equals(row.optString("status")))missing++;}}
        String summary="包摘要："+(archives==null?0:archives.length())+"\n块摘要："+(blocks==null?0:blocks.length())+
            "（逻辑合计 "+ModPresentation.volume(bytes)+"）\n缺失或长度异常："+missing+
            "\n可用空间："+ModPresentation.volume(report.optLong("freeBytes"))+
            "\n错误："+(errors==null?0:errors.length())+"\n\n仅为只读引用统计，现存块尚未全量复验；不清理、不改变存档。";
        AlertDialog popup=new AlertDialog.Builder(context).setTitle("内容库与回退引用").setMessage(summary).setPositiveButton("知道了",null).create();host.showDialog(popup,null);
    }
    private void coverage(LinearLayout body){
        fit(body,command("选择、验证或回退引擎",false,controller::chooseEngine),0);
        fit(body,command("查看内容库与回退引用",false,controller::storageReport),6);
        fit(body,command("检查可清理的内容块",false,controller::scanUnusedBlocks),6);
        add(body,text("仅独立测试包、同签名且更高版本；系统将再次要求确认。",13,muted,false),4);
        if(state!=null && !state.liveProposalRevision.isEmpty()){
            final String revision=state.liveProposalRevision;
            if("invalid".equals(revision))add(body,text("游戏设置提案损坏，未修改配置。",14,muted,false),6);
            else fit(body,command("合并游戏实时设置",false,()->confirm("合并游戏设置？",
                    state.liveProposalSummary+"\n\n将重新验证原锁、包签名和依赖；若配置或提案已变化则保留提案，不覆盖当前配置。",
                    ()->controller.applyLiveSettings(revision))),6);
            if(!"invalid".equals(revision))fit(body,command("归档游戏设置提案",false,()->confirm("归档待处理设置？",
                    "不将它们应用到当前配置，提案会保留在应用私有历史中。",()->controller.archiveLiveSettings(revision))),6);
        }
        add(body,text("当前配置",18,ink,true),0);
        if(state==null || state.lock==null){add(body,text("当前配置未知。",14,muted,false),8);}
        else {
            JSONArray order=state.lock.optJSONArray("order");
            add(body,text("启用顺序："+join(order),14,ink,false),8);
            LinearLayout choices=line(true);
            share(choices,command("冲突选择",false,this::savedChoices),0);
            share(choices,command("Hook 顺序",false,this::hookChoices),8);
            add(body,choices,8);
        }
        add(body,text("游戏加载记录",18,ink,true),18);
        add(body,text(session==null?"暂无记录":session.summary()+"  "+session.time,14,muted,false),8);
        if(session!=null){
            pair(body,"活动锁",session.lockSha256);
            for(Map.Entry<String,String> entry:session.packages.entrySet())
                pair(body,"已挂载 "+entry.getKey(),entry.getValue());
            TreeMap<String,Integer> observed=new TreeMap<>();
            for(Map.Entry<String,String> entry:session.owners.entrySet()){
                String label=resourceGroup(entry.getKey())+" ← "+entry.getValue();
                observed.put(label,observed.containsKey(label)?observed.get(label)+1:1);
            }
            for(Map.Entry<String,Integer> entry:observed.entrySet())
                pair(body,"已读取",entry.getKey()+"（"+entry.getValue()+" 项）");
        }
        if(state!=null && state.canRollbackProfile)fit(body,command("回退配置",false,()->confirm("回退配置？","将重新验证旧配置。",controller::rollbackProfile)),12);
        if(state!=null){fit(body,command("编辑 / 粘贴 PC 配置",false,()->editProfile(state.profile)),10);
            fit(body,command("导入 PC 配置文件",false,controller::chooseProfile),8);}
        add(body,text("未观察到的资源不能视为已命中。",14,muted,false),12);
    }

    private String join(JSONArray values){
        if(values==null || values.length()==0)return "无";
        StringBuilder result=new StringBuilder();
        for(int i=0;i<values.length();i++){if(i>0)result.append(" → ");result.append(values.optString(i));}
        return result.toString();
    }
    private JSONObject profileCopy() throws JSONException{return new JSONObject(state.profile.toString());}
    private JSONObject section(JSONObject parent,String key) throws JSONException{
        JSONObject value=parent.optJSONObject(key);if(value==null){value=new JSONObject();parent.put(key,value);}return value;
    }
    private void listDialog(String title,List<String> labels,java.util.function.IntConsumer select){
        if(labels.isEmpty()){error("当前没有可调整的项目。");return;}
        AlertDialog d=new AlertDialog.Builder(context).setTitle(title)
            .setItems(labels.toArray(new String[0]),(v,i)->select.accept(i)).setNegativeButton("取消",null).create();host.showDialog(d,null);
    }
    private String resourceGroup(String key){
        String prefix="actors/palactor/";
        if(!key.startsWith(prefix))return key;
        int end=key.indexOf('/',prefix.length());return end<0?key:key.substring(0,end+1);
    }
    private void savedChoices(){
        ArrayList<String> labels=new ArrayList<>(),fields=new ArrayList<>(),keys=new ArrayList<>();
        labels.add("按资源组查看生效来源");
        for(String field:new String[]{"providers","replacements","resources"}){
            JSONObject saved=state.profile.optJSONObject(field);
            if(saved==null)continue;
            String type=field.equals("providers")?"接口":field.equals("resources")?"资源":"替换函数";
            TreeSet<String> targets=new TreeSet<>();
            for(java.util.Iterator<String> it=saved.keys();it.hasNext();)targets.add(it.next());
            for(String key:targets){
                fields.add(field);keys.add(key);
                labels.add(type+" · "+key+" ← "+saved.optString(key));
            }
        }
        if(keys.isEmpty()){resourceChoices();return;}
        listDialog("重选冲突来源",labels,i->{
            if(i==0){resourceChoices();return;}
            try {
                JSONObject next=AndroidPlan.reopen(state.profile,fields.get(i-1),keys.get(i-1));
                confirm("重新解析这一项？",labels.get(i)+"\n若仍有冲突，会要求重新选择；只有一个实现时将自动采用。其余选择不变。",
                        ()->controller.apply(next));
            }catch(JSONException e){error(e.getMessage());}
        });
    }
    private void resourceChoices(){
        // Group actor files by model directory; this makes a whole rig one choice.
        TreeMap<String,TreeSet<String>> ownersByKey=new TreeMap<>();
        for(AndroidMods.Item item:state.installed.values())if(item.enabled && item.verified){
            JSONObject resources=item.manifest.optJSONObject("resources");if(resources==null)continue;
            java.util.Iterator<String> it=resources.keys();while(it.hasNext())ownersByKey.computeIfAbsent(it.next(),k->new TreeSet<>()).add(item.id);
        }
        TreeMap<String,TreeSet<String>> groups=new TreeMap<>();
        for(Map.Entry<String,TreeSet<String>> e:ownersByKey.entrySet())if(e.getValue().size()>1)
            groups.computeIfAbsent(resourceGroup(e.getKey()),k->new TreeSet<>()).add(e.getKey());
        ArrayList<String> keys=new ArrayList<>(groups.keySet()), labels=new ArrayList<>();
        JSONObject resolved=state.lock.optJSONObject("resources");
        for(String group:keys){String key=groups.get(group).first();labels.add(group+"  ·  当前："+(resolved==null?"未知":resolved.optString(key,"未知")));}
        listDialog("选择冲突资源组",labels,i->resourceDecision(keys.get(i),groups.get(keys.get(i)),ownersByKey));
    }
    private void resourceDecision(String group,TreeSet<String> keys,TreeMap<String,TreeSet<String>> ownersByKey){
        TreeSet<String> candidates=null;
        for(String key:keys){if(candidates==null)candidates=new TreeSet<>(ownersByKey.get(key));else candidates.retainAll(ownersByKey.get(key));}
        ArrayList<String> owners=new ArrayList<>();if(candidates!=null)owners.addAll(candidates);
        ArrayList<String> labels=new ArrayList<>();labels.add("清除选择并重新解析");
        for(String owner:owners){AndroidMods.Item item=state.installed.get(owner);labels.add((item==null?owner:item.name+" · "+owner));}
        listDialog(group,labels,choice->{try{
            JSONObject next=profileCopy(),resources=section(next,"resources");
            JSONObject families=next.optJSONObject("resourceFamilies");
            if(families!=null) for(java.util.Iterator<String> it=families.keys();it.hasNext();)
                if(group.startsWith(it.next()))it.remove();
            // Remove every authored choice in this actor directory, not just a representative file.
            ArrayList<String> remove=new ArrayList<>();java.util.Iterator<String> it=resources.keys();
            while(it.hasNext()){String name=it.next();if(resourceGroup(name).equals(group))remove.add(name);}
            for(String name:remove)resources.remove(name);
            if(choice>0){String owner=owners.get(choice-1);AndroidMods.Item item=state.installed.get(owner);
                JSONObject authored=item.manifest.optJSONObject("resources");if(authored!=null){java.util.Iterator<String> paths=authored.keys();
                    while(paths.hasNext()){String name=paths.next();if(resourceGroup(name).equals(group))resources.put(name,owner);}}}
            controller.apply(next);
        }catch(JSONException e){error("无法更新资源选择："+e.getMessage());}});
    }
    private void hookChoices(){
        JSONObject hooks=state.lock.optJSONObject("hooks");ArrayList<String> targets=new ArrayList<>(), phases=new ArrayList<>(),labels=new ArrayList<>();
        if(hooks!=null){java.util.Iterator<String> it=hooks.keys();while(it.hasNext()){String target=it.next();JSONObject group=hooks.optJSONObject(target);if(group==null)continue;
            for(String phase:new String[]{"before","around","after"}){JSONArray values=group.optJSONArray(phase);if(values!=null && values.length()>1){
                targets.add(target);phases.add(phase);labels.add(target+"  ·  "+phase+"\n"+join(values));}}}}
        listDialog("选择 Hook 阶段",labels,i->hookSequence(targets.get(i),phases.get(i)));
    }
    private void hookSequence(String target,String phase){
        JSONArray current=state.lock.optJSONObject("hooks").optJSONObject(target).optJSONArray(phase);
        ArrayList<String> handlers=new ArrayList<>();for(int i=0;i<current.length();i++)handlers.add(current.optString(i));
        ArrayList<String> labels=new ArrayList<>(handlers);labels.add("反转顺序");labels.add("恢复默认顺序");
        listDialog("调整 "+phase,labels,i->{if(i>=handlers.size()){
                if(i==handlers.size())Collections.reverse(handlers); else {saveHook(target,phase,null);return;}
                saveHook(target,phase,handlers);return;}
            final int selected=i;ArrayList<String> operations=new ArrayList<>();operations.add("上移");operations.add("下移");
            listDialog(handlers.get(i),operations,op->{int other=selected+(op==0?-1:1);
                if(other<0 || other>=handlers.size()){error("已经位于边界。");return;}
                Collections.swap(handlers,selected,other);saveHook(target,phase,handlers);});});
    }
    private void saveHook(String target,String phase,List<String> handlers){try{
        JSONObject next=profileCopy(),order=section(next,"hookOrder"),phases=order.optJSONObject(target);
        if(handlers==null){if(phases!=null){phases.remove(phase);if(phases.length()==0)order.remove(target);}}
        else {if(phases==null){phases=new JSONObject();order.put(target,phases);}phases.put(phase,new JSONArray(handlers));}
        controller.apply(next);
    }catch(JSONException e){error("无法更新 Hook 顺序："+e.getMessage());}}
    private void chooseSetting(AndroidMods.Item item){
        JSONObject specs=item.manifest.optJSONObject("settings");ArrayList<String> keys=new ArrayList<>();
        java.util.Iterator<String> it=specs.keys();while(it.hasNext())keys.add(it.next());Collections.sort(keys);
        JSONObject all=state.profile.optJSONObject("settings"), saved=all==null?null:all.optJSONObject(item.id);
        ArrayList<String> labels=new ArrayList<>();for(String key:keys){JSONObject spec=specs.optJSONObject(key);
            Object value=saved!=null && saved.has(key)?saved.opt(key):spec.opt("default");labels.add(key+"  ·  "+String.valueOf(value));}
        listDialog("选择设置",labels,i->editSetting(item,keys.get(i),specs.optJSONObject(keys.get(i)),saved));
    }
    private void editSetting(AndroidMods.Item item,String key,JSONObject spec,JSONObject saved){
        String type=spec.optString("type");Object value=saved!=null && saved.has(key)?saved.opt(key):spec.opt("default");
        if(type.equals("bool")){ArrayList<String> values=new ArrayList<>();values.add("开启");values.add("关闭");values.add("恢复默认");
            listDialog(key,values,i->saveSetting(item.id,key,i==2?null:i==0));return;}
        if(!type.equals("int") && !type.equals("string")){error("不支持此设置类型。");return;}
        EditText input=new EditText(context);input.setSingleLine();input.setText(String.valueOf(value));
        if(type.equals("int"))input.setInputType(InputType.TYPE_CLASS_NUMBER|InputType.TYPE_NUMBER_FLAG_SIGNED);
        String hint=type.equals("int")?"范围 "+spec.optString("min","不限")+" 至 "+spec.optString("max","不限"):"文本值";
        AlertDialog d=new AlertDialog.Builder(context).setTitle(key).setMessage(hint).setView(input).setNegativeButton("取消",null)
            .setNeutralButton("恢复默认",(v,i)->saveSetting(item.id,key,null)).setPositiveButton("应用",(v,i)->{
                try {Object next=type.equals("int")?Long.valueOf(input.getText().toString().trim()):input.getText().toString();saveSetting(item.id,key,next);}
                catch(NumberFormatException e){error("请输入有效整数。");}}).create();host.showDialog(d,null);
    }
    private void saveSetting(String id,String key,Object value){try{
        JSONObject next=profileCopy(),all=section(next,"settings"),settings=section(all,id);
        if(value==null){settings.remove(key);if(settings.length()==0)all.remove(id);}else settings.put(key,value);
        controller.apply(next);
    }catch(JSONException e){error("无法更新设置："+e.getMessage());}}
    void importedProfile(JSONObject profile){show(page);editProfile(profile);}
    private void editProfile(JSONObject profile){
        EditText input=new EditText(context);input.setGravity(android.view.Gravity.TOP);
        input.setInputType(InputType.TYPE_CLASS_TEXT|InputType.TYPE_TEXT_FLAG_MULTI_LINE|InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        input.setMinLines(6);input.setText(profile==null?"{}":profile.toString());
        AlertDialog d=new AlertDialog.Builder(context).setTitle("PC 配置 JSON")
            .setMessage("可编辑或粘贴完整配置，包括依赖、提供者、hookOrder 和 settings；应用前会解析并检查冲突。")
            .setView(input).setNegativeButton("取消",null).setPositiveButton("检查并应用",(ignored,which)->{
                try {controller.apply(AndroidPlan.parse(input.getText().toString()));}
                catch(java.io.IOException error){error("配置无效："+error.getMessage());}
            }).create();host.showDialog(d,null);
    }
    private void trust(){LinearLayout form=line(false);form.setPadding(dp(20),dp(8),dp(20),0);
        EditText id=new EditText(context);id.setSingleLine();id.setHint("作者 ID / 包前缀");add(form,id,0);
        EditText key=new EditText(context);key.setSingleLine();key.setInputType(InputType.TYPE_CLASS_TEXT|InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        key.setHint("Ed25519 公钥（64 位十六进制）");add(form,key,4);
        AlertDialog d=new AlertDialog.Builder(context).setTitle("信任作者").setView(form).setNegativeButton("取消",null)
            .setPositiveButton("继续",(ignored,which)->{String author=id.getText().toString().trim(),publicKey=key.getText().toString().trim();
                if(author.isEmpty() || !publicKey.matches("[0-9a-f]{64}")){error("请填写作者 ID 和 64 位小写十六进制公钥。");return;}
                confirm("确认信任作者？", "请独立核对作者及公钥：\n"+author+"\n"+publicKey,()->controller.trust(author,publicKey));}).create();host.showDialog(d,null);
    }
}

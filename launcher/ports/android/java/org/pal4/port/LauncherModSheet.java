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
    void error(String message){if(waiting)show(page);AlertDialog d=new AlertDialog.Builder(context).setTitle(LauncherI18n.tr("android.mod.failed")).setMessage(message).setPositiveButton(LauncherI18n.tr("android.ok"),null).create();host.showDialog(d,null);}
    void conflict(AndroidPlan.Conflict conflict){
        if(conflict.labels==null || conflict.profiles==null || conflict.labels.length==0 || conflict.labels.length!=conflict.profiles.length){error(conflict.message);return;}
        ScrollView scroll=new ScrollView(context);
        LinearLayout body=line(false);
        body.setPadding(dp(16),dp(4),dp(16),dp(8));scroll.addView(body);
        add(body,text(conflict.message,14,ink,false),0);
        add(body,text(LauncherI18n.tr("android.sheet.explain"),13,muted,false),6);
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
            .setNegativeButton(LauncherI18n.tr("android.cancel"),null).setPositiveButton(LauncherI18n.tr("android.mod.apply"),null).create();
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
        TextView back=command("",false,this::back);back.setBackground(null);back.setContentDescription(LauncherI18n.tr("android.back"));icon(back,"back");fit(bar,back,0);
        if(page==Page.INSTALLED || page==Page.CATALOG || page==Page.COVERAGE){
            if(!compact)fit(bar,text(LauncherI18n.tr("android.mod.title"),18,ink,true),0);put(bar,new View(context),0,1,1,0);
            tab(bar,Page.INSTALLED,LauncherI18n.tr("android.mod.installed"));tab(bar,Page.CATALOG,LauncherI18n.tr("android.mod.catalog"));tab(bar,Page.COVERAGE,LauncherI18n.tr("android.mod.sources"));put(bar,new View(context),0,1,1,0);
        }else share(bar,text(page==Page.REVIEW?LauncherI18n.tr("android.mod.confirm_install"):LauncherI18n.tr("android.mod.details"),18,ink,true),4);
        if(page!=Page.REVIEW){fit(bar,command(LauncherI18n.tr("android.mod.trust"),false,this::trust),0);fit(bar,command(LauncherI18n.tr("android.mod.import"),false,this::imports),4);}
        add(screen,bar,0);View divider=new View(context);divider.setBackgroundColor(edge);put(screen,divider,MATCH_PARENT,1,0,0);
        if(page==Page.INSTALLED || page==Page.CATALOG){
            if(state==null){add(screen,text(LauncherI18n.tr("android.mod.unknown"),16,danger,false),16);fit(screen,command(LauncherI18n.tr("android.mod.recheck"),false,controller::verify),8);return;}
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
                String name=item.name+(item.system?LauncherI18n.tr("android.sheet.base"):"");
                if(work!=null)name=work.optString("name")+" · "+LauncherI18n.trf("android.sheet.parts", work.optJSONArray("members").length());
                AndroidMods.Item bundled=state.catalog.get(item.id);
                if(installed!=null && bundled!=null && !installed.sha256.equals(bundled.sha256)) {
                    String notice=AndroidMods.bundledBaseUpdate(installed,bundled).message();
                    name+="  ·  "+(notice.isEmpty()?LauncherI18n.tr("android.mod.variant"):notice);
                }
                rows.add(new ModIndexView.Row(item.id,name,item.version,item.sourceLabel(),ModPresentation.volume(size),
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
        TextView v=text(value==null?LauncherI18n.tr("android.sheet.unknown"):value,14,ink,false);v.setTextIsSelectable(true);share(row,v,8);add(body,row,7);}
    private void confirm(String title,String message,Runnable action){AlertDialog d=new AlertDialog.Builder(context).setTitle(title).setMessage(message)
        .setNegativeButton(LauncherI18n.tr("android.cancel"),null).setPositiveButton(LauncherI18n.tr("android.sheet.confirm"),(v,i)->action.run()).create();host.showDialog(d,null);}
    private boolean isBase(AndroidMods.Item item){return item.manifest!=null && "base".equals(item.manifest.optString("role"));}
    private void detail(LinearLayout body){
        if(state==null || selected==null){add(body,text(LauncherI18n.tr("android.sheet.status"),16,danger,false),0);return;}
        AndroidMods.Item installed=state.installed.get(selected),item=installed!=null?installed:state.catalog.get(selected);
        if(item==null){add(body,text(LauncherI18n.tr("android.sheet.gone"),16,muted,false),0);return;}
        JSONObject work=item.manifest.optJSONObject("work");
        add(body,text((work==null?item.name:work.optString("name"))+(item.system?LauncherI18n.tr("android.sheet.base"):""),20,ink,true),0);
        if(work!=null){
            pair(body,LauncherI18n.tr("android.mod.work"),work.optString("id"));
            pair(body,LauncherI18n.tr("android.mod.group"),LauncherI18n.tr("android.mod.group_hint"));
            JSONArray parts=work.optJSONArray("members");
            for(int i=0;parts!=null && i<parts.length();i++){
                AndroidMods.Item child=state.installed.get(parts.optString(i));
                pair(body,LauncherI18n.trf("android.sheet.part", (i+1)),parts.optString(i)+(child==null?LauncherI18n.tr("android.sheet.missing"):" · "+ModPresentation.volume(child.size)));
            }
            if(item.enabled && work.optJSONArray("families").length()>0)
                fit(body,command(LauncherI18n.tr("android.sheet.resources"),false,()->{
                    try {
                        JSONObject next=profileCopy();
                        AndroidPlan.chooseFamilies(next,AndroidPlan.workFamilies(work,state.installed));
                        controller.apply(next);
                    } catch(Exception e){error(e.getMessage());}
                }),10);
        }
        add(body,text(item.description==null?"":item.description,14,muted,false),6);
        pair(body,LauncherI18n.tr("android.mod.id"),item.id);pair(body,LauncherI18n.tr("android.mod.author"),item.author);pair(body,LauncherI18n.tr("android.mod.version"),item.version);pair(body,LauncherI18n.tr("android.mod.source"),item.sourceLabel());
        pair(body,LauncherI18n.tr("android.mod.fingerprint"),item.fingerprint);pair(body,LauncherI18n.tr("android.mod.digest"),item.sha256);
        JSONObject origin=item.manifest.optJSONObject("origin");
        if(item.verified && origin!=null){
            pair(body,LauncherI18n.tr("android.sheet.original"),origin.optString("name")+" · "+origin.optString("author")+" "+origin.optString("version"));
            pair(body,LauncherI18n.tr("android.sheet.digest"),origin.optString("sha256"));
            pair(body,LauncherI18n.tr("android.sheet.source"),origin.optString("sourceKey"));
        }

        if(installed!=null)pair(body,LauncherI18n.tr("android.mod.resources"),String.valueOf(item.resources));
        if(installed==null){fit(body,command(LauncherI18n.tr("android.mod.base_install"),true,()->controller.preview(item.id,null)),12);return;}
        pair(body,LauncherI18n.tr("android.mod.verify"),installed.diagnostic);
        AndroidMods.Item bundled=state.catalog.get(item.id);
        if(bundled!=null && (!installed.verified || !installed.sha256.equals(bundled.sha256))){
            pair(body,LauncherI18n.tr("android.mod.base_version"),bundled.version);
            pair(body,LauncherI18n.tr("android.mod.base_digest"),bundled.sha256);
            AndroidMods.BaseUpdate update=AndroidMods.bundledBaseUpdate(installed,bundled);
            if(installed.system) {
                pair(body,LauncherI18n.tr("android.sheet.update"),update.message());
                if(update == AndroidMods.BaseUpdate.NEWER)
                    fit(body,command(LauncherI18n.tr("android.sheet.preview"),true,()->confirm(LauncherI18n.tr("android.sheet.upgrade"),
                        LauncherI18n.trf("android.sheet.upgrade_hint", installed.version, bundled.version),
                        ()->controller.preview(item.id,null))),10);
            } else fit(body,command(LauncherI18n.tr("android.sheet.switch"),true,()->controller.preview(item.id,null)),10);
        }
        if(installed.blockCount>0) {
            blocks(body,installed);
            fit(body,command(LauncherI18n.tr("android.sheet.repair"),false,()->controller.selectBlocks(installed)),8);
            fit(body,command(LauncherI18n.tr("android.sheet.download"),false,()->signedBlockIndex(installed)),8);
        }
        if(installed.verified){
            JSONObject resources=installed.manifest.optJSONObject("resources");
            if(resources!=null && resources.has("docs/"+installed.id+"/index.json"))
                fit(body,command(LauncherI18n.tr("android.sheet.export"),true,()->controller.chooseDocuments(installed)),10);
            fit(body,command(LauncherI18n.tr("android.sheet.wardrobe"),false,()->controller.wardrobePreview(installed.id)),10);
            fit(body,command(LauncherI18n.tr("android.sheet.revoke"),false,()->confirm(LauncherI18n.tr("android.sheet.revoke_ask"),LauncherI18n.tr("android.sheet.revoke_hint"),controller::wardrobeRevoke)),6);
        }
        JSONObject specs=installed.manifest.optJSONObject("settings");
        if(specs!=null && specs.length()>0)
            fit(body,command(LauncherI18n.tr("android.sheet.settings"),false,()->chooseSetting(installed)),10);
        if(isBase(installed)){
            String current=state.profile==null?"":state.profile.optString("base");
            if(current.equals(item.id)) add(body,text(LauncherI18n.tr("android.sheet.world"),14,good,true),8);
            else fit(body,command(LauncherI18n.tr("android.sheet.switch_world"),true,()->confirm(LauncherI18n.tr("android.sheet.world_ask"),LauncherI18n.tr("android.sheet.world_hint"),()->{
                JSONObject profile=new JSONObject();try{profile.put("base",item.id);profile.put("enabled",new org.json.JSONArray());}
                catch(org.json.JSONException e){error(LauncherI18n.tr("android.sheet.create"));return;}controller.apply(profile);
            })),10);
        }
        LinearLayout actions=line(true);share(actions,command(LauncherI18n.tr("android.sheet.verify"),false,controller::verify),0);
        if(!installed.system){share(actions,command(work==null?LauncherI18n.tr("android.mod.uninstall"):LauncherI18n.tr("android.sheet.group"),false,()->confirm(LauncherI18n.trf("android.sheet.remove", (work==null?item.name:work.optString("name"))),LauncherI18n.tr("android.sheet.keep"),()->controller.remove(item.id))),8);
        }
        if(installed.canRollback)share(actions,command(LauncherI18n.trf("android.sheet.rollback", installed.rollbackVersion),false,()->confirm(LauncherI18n.tr("android.sheet.rollback_ask"),LauncherI18n.tr("android.sheet.signature"),()->controller.rollback(item.id))),8);
        add(body,actions,12);
    }
    void wardrobePreview(JSONObject preview) {
        if(waiting)show(page);
        JSONObject groups=preview.optJSONObject("groups");
        ArrayList<String> actors=new ArrayList<>();
        if(groups!=null){java.util.Iterator<String> it=groups.keys();while(it.hasNext())actors.add(it.next());}
        java.util.Collections.sort(actors);
        if(actors.isEmpty()){error(LauncherI18n.tr("android.sheet.no_actors"));return;}
        String[] labels=new String[actors.size()];
        for(int i=0;i<actors.size();i++)labels[i]=LauncherI18n.trf("android.sheet.actor", actors.get(i), groups.optJSONArray(actors.get(i)).length());
        AlertDialog choose=new AlertDialog.Builder(context).setTitle(LauncherI18n.tr("android.sheet.outfit"))
            .setItems(labels,(d,index)->{
                String actor=actors.get(index);JSONArray list=groups.optJSONArray(actor);
                String[] names=new String[list.length()];boolean[] checked=new boolean[list.length()];
                for(int j=0;j<list.length();j++){names[j]=list.optString(j);checked[j]=true;}
                AlertDialog resources=new AlertDialog.Builder(context).setTitle(LauncherI18n.trf("android.sheet.select", actor))
                    .setMultiChoiceItems(names,checked,(dialog,which,on)->checked[which]=on)
                    .setNegativeButton(LauncherI18n.tr("android.cancel"),null).setPositiveButton(LauncherI18n.tr("android.sheet.next"),(dialog,which)->{
                        JSONArray selected=new JSONArray();for(int j=0;j<names.length;j++)if(checked[j])selected.put(names[j]);
                        if(selected.length()==0){error(LauncherI18n.tr("android.sheet.minimum"));return;}
                        android.widget.EditText part=new android.widget.EditText(context);part.setSingleLine(true);part.setText("body");
                        AlertDialog approve=new AlertDialog.Builder(context).setTitle(LauncherI18n.tr("android.sheet.grant"))
                            .setMessage(LauncherI18n.trf("android.sheet.wear", selected.length()))
                            .setView(part).setNegativeButton(LauncherI18n.tr("android.cancel"),null)
                            .setPositiveButton(LauncherI18n.tr("android.sheet.allow"),(d2,w2)->controller.wardrobeAuthorize(preview.optString("package"),actor,
                                part.getText().toString().trim(),preview.optString("digest"),selected)).create();host.showDialog(approve,null);
                    }).create();host.showDialog(resources,null);
            }).setNegativeButton(LauncherI18n.tr("android.cancel"),null).create();host.showDialog(choose,null);
    }
    void chooseCollection(OfflineCollection source){
        show(page);
        if(state==null){error(LauncherI18n.tr("android.sheet.check"));return;}
        List<String> ids=new ArrayList<>(source.rows.keySet());
        String[] labels=new String[ids.size()];
        for(int i=0;i<labels.length;++i){
            String name=ids.get(i);
            labels[i]=(state.installed.containsKey(name)?LauncherI18n.tr("android.sheet.installed"):"")+source.label(name);
        }
        TreeSet<String> selectedIds=new TreeSet<>();
        AlertDialog list=new AlertDialog.Builder(context)
            .setTitle(LauncherI18n.tr("android.sheet.offline"))
            .setMultiChoiceItems(labels,null,(d,index,checked)->{
                if(checked)selectedIds.add(ids.get(index));else selectedIds.remove(ids.get(index));
            }).setNeutralButton(LauncherI18n.tr("android.sheet.all"),null).setNegativeButton(LauncherI18n.tr("android.cancel"),null).setPositiveButton(LauncherI18n.tr("android.sheet.prerequisites"),null).create();
        host.showDialog(list,null);
        list.getButton(AlertDialog.BUTTON_NEUTRAL).setOnClickListener(v->{
            boolean addAll=selectedIds.size()!=ids.size();
            selectedIds.clear();if(addAll)selectedIds.addAll(ids);
            for(int i=0;i<ids.size();++i)list.getListView().setItemChecked(i,addAll);
            list.getButton(AlertDialog.BUTTON_NEUTRAL).setText(addAll?LauncherI18n.tr("android.sheet.clear"):LauncherI18n.tr("android.sheet.all"));
        });
        list.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v->{
            try{
                java.util.Set<String> batch=OfflineCollection.select(source.rows,selectedIds,state.installed.keySet());
                TreeSet<String> extra=new TreeSet<>(batch);extra.removeAll(selectedIds);
                EditText signer=new EditText(context);signer.setSingleLine();
                signer.setInputType(InputType.TYPE_CLASS_TEXT|InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
                signer.setHint(LauncherI18n.tr("android.sheet.independent"));
                AlertDialog approval=new AlertDialog.Builder(context).setTitle(LauncherI18n.tr("android.sheet.verify_key"))
                    .setMessage(OfflineCollection.CREDIT+LauncherI18n.trf("android.sheet.batch", batch.size(), extra))
                    .setView(signer).setNegativeButton(LauncherI18n.tr("android.back"),null).setPositiveButton(LauncherI18n.tr("android.sheet.start"),null).create();
                host.showDialog(approval,null);
                approval.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(button->{
                    String key=signer.getText().toString().trim().toLowerCase(java.util.Locale.ROOT);
                    if(!key.matches("[0-9a-f]{64}")){signer.setError(LauncherI18n.tr("android.sheet.full_key"));return;}
                    for(String name:batch)if(!key.equals(source.rows.get(name).optString("key"))){
                        signer.setError(LauncherI18n.trf("android.sheet.signer", name));return;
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
        add(body,text(OfflineCollection.CREDIT+" · "+LauncherI18n.trf("android.sheet.verified", candidates.size()),16,ink,true),0);
        pair(body,LauncherI18n.tr("android.mod.fingerprint"),first.fingerprint);
        if(storageBudget!=null)pair(body,LauncherI18n.tr("android.sheet.blocks"),ModPresentation.volume(storageBudget.optLong("blockMissingBytes")));
        add(body,text(LauncherI18n.tr("android.sheet.trust"),14,muted,false),10);
        LinearLayout actions=line(true);
        share(actions,command(LauncherI18n.tr("android.cancel"),false,controller::cancelPreview),0);
        share(actions,command(LauncherI18n.tr("android.mod.confirm_install"),true,controller::applyPreview),8);add(body,actions,10);
        StringBuilder summary=new StringBuilder();
        for(AndroidMods.Preview item:candidates)
            summary.append(item.credit).append(" · ").append(item.id).append(" · ").append(item.blockCount).append(LauncherI18n.tr("android.sheet.unit"));
        add(body,text(summary.toString(),14,ink,false),10);
    }

    private void imports() {
        AlertDialog picker=new AlertDialog.Builder(context).setTitle(LauncherI18n.tr("android.mod.import"))
            .setItems(new String[]{LauncherI18n.tr("android.sheet.local"),LauncherI18n.tr("android.sheet.profile"),LauncherI18n.tr("android.sheet.signed"),LauncherI18n.tr("android.sheet.collection")},
                (dialog,index)->{if(index==0)controller.choose();else if(index==1)controller.chooseProfile();else if(index==2)controller.chooseFeed();else controller.chooseCollection();})
            .setNegativeButton(LauncherI18n.tr("android.cancel"),null).create();
        host.showDialog(picker,null);
    }
    private void blocks(LinearLayout body,AndroidMods.Info item) {
        pair(body,LauncherI18n.tr("android.sheet.external"),LauncherI18n.trf("android.sheet.volume", item.blockCount, ModPresentation.volume(item.blockBytes)));
    }
    private void review(LinearLayout body){if(candidates==null){add(body,text(LauncherI18n.tr("android.sheet.pending"),16,muted,false),0);return;}
        if(!candidates.isEmpty() && candidates.get(0).collection){reviewCollection(body);return;}
        boolean external=false, missing=false;
        for(AndroidMods.Preview candidate:candidates){
        add(body,text(candidate.name+"  " + candidate.version,20,ink,true),0);pair(body,LauncherI18n.tr("android.mod.id"),candidate.id);pair(body,LauncherI18n.tr("android.mod.author"),candidate.author);
        pair(body,LauncherI18n.tr("android.mod.source"),candidate.sourceLabel());pair(body,LauncherI18n.tr("android.mod.fingerprint"),candidate.fingerprint);pair(body,LauncherI18n.tr("android.mod.digest"),candidate.sha256);
        if(candidate.blockCount>0){
            external=true;blocks(body,candidate);
            fit(body,command(LauncherI18n.tr("android.sheet.fetch"),false,()->signedBlockIndex(candidate)),4);
            if(!importedBlocks && candidate.blockIssue!=null){
                missing=true;add(body,text(candidate.blockIssue,14,danger,false),8);
            }
        }
        }
        if(external){
            add(body,text(importedBlocks?LauncherI18n.tr("android.sheet.publish"):LauncherI18n.tr("android.sheet.folder"),14,muted,false),10);
            fit(body,command(LauncherI18n.tr("android.sheet.choose"),false,()->controller.selectBlocks(null)),6);
        }
        if(storageBudget!=null){
            String note=LauncherI18n.trf("android.sheet.budget", ModPresentation.volume(storageBudget.optLong("conservativeAdditionalBytes")), ModPresentation.volume(storageBudget.optLong("freeBytes")));
            add(body,text(note,14,storageBudget.optBoolean("fits")?muted:danger,false),8);
        }
        add(body,text(LauncherI18n.trf("android.sheet.install_hint", candidates.size()),14,muted,false),10);
        TextView install=command(LauncherI18n.tr("android.mod.confirm_install"),true,controller::applyPreview);
        install.setEnabled(!missing);install.setAlpha(missing?0.45f:1f);
        LinearLayout actions=line(true);share(actions,command(LauncherI18n.tr("android.cancel"),false,controller::cancelPreview),0);share(actions,install,8);add(body,actions,10);
    }
    private void signedBlockIndex(AndroidMods.Info item){
        android.widget.EditText address=new android.widget.EditText(context);
        address.setSingleLine(true);address.setHint("https://…/blocks.json");
        AlertDialog input=new AlertDialog.Builder(context).setTitle(LauncherI18n.tr("android.sheet.index"))
            .setMessage(LauncherI18n.tr("android.sheet.https"))
            .setView(address).setNegativeButton(LauncherI18n.tr("android.cancel"),null).setPositiveButton(LauncherI18n.tr("android.sheet.verify_download"),(dialog,which)->{
                String url=address.getText().toString().trim();if(url.isEmpty()){error(LauncherI18n.tr("android.sheet.url"));return;}
                if(item instanceof AndroidMods.Preview)controller.importSignedPreviewBlocks((AndroidMods.Preview)item,url,url+".sig");
                else controller.importSignedBlocks((AndroidMods.Item)item,url,url+".sig");
            }).create();
        host.showDialog(input,null);
    }
    void confirmCollection(JSONObject report){
        if(waiting)show(page);JSONArray files=report.optJSONArray("files");int count=files==null?0:files.length();
        AlertDialog popup=new AlertDialog.Builder(context).setTitle(LauncherI18n.tr("android.sheet.clean"))
            .setMessage(LauncherI18n.trf("android.sheet.clean_hint", count, ModPresentation.volume(report.optLong("bytes"))))
            .setNegativeButton(LauncherI18n.tr("android.cancel"),null).setPositiveButton(LauncherI18n.tr("android.sheet.remove_blocks"),(d,w)->controller.collectUnusedBlocks()).create();host.showDialog(popup,null);
    }
    void storageCollected(JSONObject report){
        if(waiting)show(page);JSONArray files=report.optJSONArray("files");
        AlertDialog popup=new AlertDialog.Builder(context).setTitle(LauncherI18n.tr("android.sheet.done")).setMessage(LauncherI18n.trf("android.sheet.cleaned", (files==null?0:files.length())))
            .setPositiveButton(LauncherI18n.tr("android.ok"),null).create();host.showDialog(popup,null);
    }
    void storageReport(JSONObject report){
        if(waiting)show(page);
        JSONObject archives=report.optJSONObject("archives"),blocks=report.optJSONObject("blocks");
        JSONArray errors=report.optJSONArray("errors");long bytes=0;int missing=0;
        if(blocks!=null)for(java.util.Iterator<String> it=blocks.keys();it.hasNext();){JSONObject row=blocks.optJSONObject(it.next());if(row!=null){bytes+=row.optLong("bytes");if(!"present-unverified".equals(row.optString("status")))missing++;}}
        String summary=LauncherI18n.trf("android.sheet.summary", (archives==null?0:archives.length()), (blocks==null?0:blocks.length()), ModPresentation.volume(bytes), missing, ModPresentation.volume(report.optLong("freeBytes")), (errors==null?0:errors.length()));
        AlertDialog popup=new AlertDialog.Builder(context).setTitle(LauncherI18n.tr("android.sheet.library")).setMessage(summary).setPositiveButton(LauncherI18n.tr("android.ok"),null).create();host.showDialog(popup,null);
    }
    private void coverage(LinearLayout body){
        fit(body,command(LauncherI18n.tr("android.sheet.engine"),false,controller::chooseEngine),0);
        fit(body,command(LauncherI18n.tr("android.sheet.inspect"),false,controller::storageReport),6);
        fit(body,command(LauncherI18n.tr("android.sheet.inspect_blocks"),false,controller::scanUnusedBlocks),6);
        add(body,text(LauncherI18n.tr("android.sheet.test"),13,muted,false),4);
        if(state!=null && !state.liveProposalRevision.isEmpty()){
            final String revision=state.liveProposalRevision;
            if("invalid".equals(revision))add(body,text(LauncherI18n.tr("android.sheet.damaged"),14,muted,false),6);
            else fit(body,command(LauncherI18n.tr("android.sheet.merge"),false,()->confirm(LauncherI18n.tr("android.sheet.merge_ask"),
                    state.liveProposalSummary+LauncherI18n.tr("android.sheet.merge_hint"),
                    ()->controller.applyLiveSettings(revision))),6);
            if(!"invalid".equals(revision))fit(body,command(LauncherI18n.tr("android.sheet.archive"),false,()->confirm(LauncherI18n.tr("android.sheet.archive_ask"),
                    LauncherI18n.tr("android.sheet.archive_hint"),()->controller.archiveLiveSettings(revision))),6);
        }
        add(body,text(LauncherI18n.tr("android.sheet.current"),18,ink,true),0);
        if(state==null || state.lock==null){add(body,text(LauncherI18n.tr("android.sheet.unavailable"),14,muted,false),8);}
        else {
            JSONArray order=state.lock.optJSONArray("order");
            add(body,text(LauncherI18n.trf("android.sheet.order", join(order)),14,ink,false),8);
            LinearLayout choices=line(true);
            share(choices,command(LauncherI18n.tr("android.sheet.conflicts"),false,this::savedChoices),0);
            share(choices,command(LauncherI18n.tr("android.sheet.hooks"),false,this::hookChoices),8);
            add(body,choices,8);
        }
        add(body,text(LauncherI18n.tr("android.sheet.log"),18,ink,true),18);
        add(body,text(session==null?LauncherI18n.tr("android.sheet.no_log"):session.summary()+"  "+session.time,14,muted,false),8);
        if(session!=null){
            pair(body,LauncherI18n.tr("android.sheet.lock"),session.lockSha256);
            for(Map.Entry<String,String> entry:session.packages.entrySet())
                pair(body,LauncherI18n.trf("android.sheet.mounted", entry.getKey()),entry.getValue());
            TreeMap<String,Integer> observed=new TreeMap<>();
            for(Map.Entry<String,String> entry:session.owners.entrySet()){
                String label=resourceGroup(entry.getKey())+" ← "+entry.getValue();
                observed.put(label,observed.containsKey(label)?observed.get(label)+1:1);
            }
            for(Map.Entry<String,Integer> entry:observed.entrySet())
                pair(body,LauncherI18n.tr("android.sheet.read"),LauncherI18n.trf("android.sheet.items", entry.getKey(), entry.getValue()));
        }
        if(state!=null && state.canRollbackProfile)fit(body,command(LauncherI18n.tr("android.sheet.restore"),false,()->confirm(LauncherI18n.tr("android.sheet.restore_ask"),LauncherI18n.tr("android.sheet.restore_hint"),controller::rollbackProfile)),12);
        if(state!=null){fit(body,command(LauncherI18n.tr("android.sheet.edit"),false,()->editProfile(state.profile)),10);
            fit(body,command(LauncherI18n.tr("android.sheet.import"),false,controller::chooseProfile),8);}
        add(body,text(LauncherI18n.tr("android.sheet.observed"),14,muted,false),12);
    }

    private String join(JSONArray values){
        if(values==null || values.length()==0)return LauncherI18n.tr("android.sheet.none");
        StringBuilder result=new StringBuilder();
        for(int i=0;i<values.length();i++){if(i>0)result.append(" → ");result.append(values.optString(i));}
        return result.toString();
    }
    private JSONObject profileCopy() throws JSONException{return new JSONObject(state.profile.toString());}
    private JSONObject section(JSONObject parent,String key) throws JSONException{
        JSONObject value=parent.optJSONObject(key);if(value==null){value=new JSONObject();parent.put(key,value);}return value;
    }
    private void listDialog(String title,List<String> labels,java.util.function.IntConsumer select){
        if(labels.isEmpty()){error(LauncherI18n.tr("android.sheet.fixed"));return;}
        AlertDialog d=new AlertDialog.Builder(context).setTitle(title)
            .setItems(labels.toArray(new String[0]),(v,i)->select.accept(i)).setNegativeButton(LauncherI18n.tr("android.cancel"),null).create();host.showDialog(d,null);
    }
    private String resourceGroup(String key){
        String prefix="actors/palactor/";
        if(!key.startsWith(prefix))return key;
        int end=key.indexOf('/',prefix.length());return end<0?key:key.substring(0,end+1);
    }
    private void savedChoices(){
        ArrayList<String> labels=new ArrayList<>(),fields=new ArrayList<>(),keys=new ArrayList<>();
        labels.add(LauncherI18n.tr("android.sheet.groups"));
        for(String field:new String[]{"providers","replacements","resources"}){
            JSONObject saved=state.profile.optJSONObject(field);
            if(saved==null)continue;
            String type=field.equals("providers")?LauncherI18n.tr("android.sheet.api"):field.equals("resources")?LauncherI18n.tr("android.mod.resources"):LauncherI18n.tr("android.sheet.functions");
            TreeSet<String> targets=new TreeSet<>();
            for(java.util.Iterator<String> it=saved.keys();it.hasNext();)targets.add(it.next());
            for(String key:targets){
                fields.add(field);keys.add(key);
                labels.add(type+" · "+key+" ← "+saved.optString(key));
            }
        }
        if(keys.isEmpty()){resourceChoices();return;}
        listDialog(LauncherI18n.tr("android.sheet.reselect"),labels,i->{
            if(i==0){resourceChoices();return;}
            try {
                JSONObject next=AndroidPlan.reopen(state.profile,fields.get(i-1),keys.get(i-1));
                confirm(LauncherI18n.tr("android.sheet.resolve"),labels.get(i)+LauncherI18n.tr("android.sheet.resolve_hint"),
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
        for(String group:keys){String key=groups.get(group).first();labels.add(group+LauncherI18n.tr("android.sheet.now")+(resolved==null?LauncherI18n.tr("android.sheet.unknown"):resolved.optString(key,LauncherI18n.tr("android.sheet.unknown"))));}
        listDialog(LauncherI18n.tr("android.sheet.select_group"),labels,i->resourceDecision(keys.get(i),groups.get(keys.get(i)),ownersByKey));
    }
    private void resourceDecision(String group,TreeSet<String> keys,TreeMap<String,TreeSet<String>> ownersByKey){
        TreeSet<String> candidates=null;
        for(String key:keys){if(candidates==null)candidates=new TreeSet<>(ownersByKey.get(key));else candidates.retainAll(ownersByKey.get(key));}
        ArrayList<String> owners=new ArrayList<>();if(candidates!=null)owners.addAll(candidates);
        ArrayList<String> labels=new ArrayList<>();labels.add(LauncherI18n.tr("android.sheet.reset"));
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
        }catch(JSONException e){error(LauncherI18n.trf("android.sheet.resource_error", e.getMessage()));}});
    }
    private void hookChoices(){
        JSONObject hooks=state.lock.optJSONObject("hooks");ArrayList<String> targets=new ArrayList<>(), phases=new ArrayList<>(),labels=new ArrayList<>();
        if(hooks!=null){java.util.Iterator<String> it=hooks.keys();while(it.hasNext()){String target=it.next();JSONObject group=hooks.optJSONObject(target);if(group==null)continue;
            for(String phase:new String[]{"before","around","after"}){JSONArray values=group.optJSONArray(phase);if(values!=null && values.length()>1){
                targets.add(target);phases.add(phase);labels.add(target+"  ·  "+phase+"\n"+join(values));}}}}
        listDialog(LauncherI18n.tr("android.sheet.phase"),labels,i->hookSequence(targets.get(i),phases.get(i)));
    }
    private void hookSequence(String target,String phase){
        JSONArray current=state.lock.optJSONObject("hooks").optJSONObject(target).optJSONArray(phase);
        ArrayList<String> handlers=new ArrayList<>();for(int i=0;i<current.length();i++)handlers.add(current.optString(i));
        ArrayList<String> labels=new ArrayList<>(handlers);labels.add(LauncherI18n.tr("android.sheet.reverse"));labels.add(LauncherI18n.tr("android.sheet.default_order"));
        listDialog(LauncherI18n.trf("android.sheet.adjust", phase),labels,i->{if(i>=handlers.size()){
                if(i==handlers.size())Collections.reverse(handlers); else {saveHook(target,phase,null);return;}
                saveHook(target,phase,handlers);return;}
            final int selected=i;ArrayList<String> operations=new ArrayList<>();operations.add(LauncherI18n.tr("android.sheet.up"));operations.add(LauncherI18n.tr("android.sheet.down"));
            listDialog(handlers.get(i),operations,op->{int other=selected+(op==0?-1:1);
                if(other<0 || other>=handlers.size()){error(LauncherI18n.tr("android.sheet.edge"));return;}
                Collections.swap(handlers,selected,other);saveHook(target,phase,handlers);});});
    }
    private void saveHook(String target,String phase,List<String> handlers){try{
        JSONObject next=profileCopy(),order=section(next,"hookOrder"),phases=order.optJSONObject(target);
        if(handlers==null){if(phases!=null){phases.remove(phase);if(phases.length()==0)order.remove(target);}}
        else {if(phases==null){phases=new JSONObject();order.put(target,phases);}phases.put(phase,new JSONArray(handlers));}
        controller.apply(next);
    }catch(JSONException e){error(LauncherI18n.trf("android.sheet.hook_error", e.getMessage()));}}
    private void chooseSetting(AndroidMods.Item item){
        JSONObject specs=item.manifest.optJSONObject("settings");ArrayList<String> keys=new ArrayList<>();
        java.util.Iterator<String> it=specs.keys();while(it.hasNext())keys.add(it.next());Collections.sort(keys);
        JSONObject all=state.profile.optJSONObject("settings"), saved=all==null?null:all.optJSONObject(item.id);
        ArrayList<String> labels=new ArrayList<>();for(String key:keys){JSONObject spec=specs.optJSONObject(key);
            Object value=saved!=null && saved.has(key)?saved.opt(key):spec.opt("default");labels.add(key+"  ·  "+String.valueOf(value));}
        listDialog(LauncherI18n.tr("android.sheet.option"),labels,i->editSetting(item,keys.get(i),specs.optJSONObject(keys.get(i)),saved));
    }
    private void editSetting(AndroidMods.Item item,String key,JSONObject spec,JSONObject saved){
        String type=spec.optString("type");Object value=saved!=null && saved.has(key)?saved.opt(key):spec.opt("default");
        if(type.equals("bool")){ArrayList<String> values=new ArrayList<>();values.add(LauncherI18n.tr("android.sheet.on"));values.add(LauncherI18n.tr("android.close"));values.add(LauncherI18n.tr("android.sheet.default"));
            listDialog(key,values,i->saveSetting(item.id,key,i==2?null:i==0));return;}
        if(!type.equals("int") && !type.equals("string")){error(LauncherI18n.tr("android.sheet.unsupported"));return;}
        EditText input=new EditText(context);input.setSingleLine();input.setText(String.valueOf(value));
        if(type.equals("int"))input.setInputType(InputType.TYPE_CLASS_NUMBER|InputType.TYPE_NUMBER_FLAG_SIGNED);
        String hint=type.equals("int")?LauncherI18n.trf("android.sheet.range", spec.optString("min",LauncherI18n.tr("android.sheet.unlimited")), spec.optString("max",LauncherI18n.tr("android.sheet.unlimited"))):LauncherI18n.tr("android.sheet.value");
        AlertDialog d=new AlertDialog.Builder(context).setTitle(key).setMessage(hint).setView(input).setNegativeButton(LauncherI18n.tr("android.cancel"),null)
            .setNeutralButton(LauncherI18n.tr("android.sheet.default"),(v,i)->saveSetting(item.id,key,null)).setPositiveButton(LauncherI18n.tr("android.sheet.apply"),(v,i)->{
                try {Object next=type.equals("int")?Long.valueOf(input.getText().toString().trim()):input.getText().toString();saveSetting(item.id,key,next);}
                catch(NumberFormatException e){error(LauncherI18n.tr("android.sheet.integer"));}}).create();host.showDialog(d,null);
    }
    private void saveSetting(String id,String key,Object value){try{
        JSONObject next=profileCopy(),all=section(next,"settings"),settings=section(all,id);
        if(value==null){settings.remove(key);if(settings.length()==0)all.remove(id);}else settings.put(key,value);
        controller.apply(next);
    }catch(JSONException e){error(LauncherI18n.trf("android.sheet.save_error", e.getMessage()));}}
    void importedProfile(JSONObject profile){show(page);editProfile(profile);}
    private void editProfile(JSONObject profile){
        EditText input=new EditText(context);input.setGravity(android.view.Gravity.TOP);
        input.setInputType(InputType.TYPE_CLASS_TEXT|InputType.TYPE_TEXT_FLAG_MULTI_LINE|InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        input.setMinLines(6);input.setText(profile==null?"{}":profile.toString());
        AlertDialog d=new AlertDialog.Builder(context).setTitle(LauncherI18n.tr("android.sheet.json"))
            .setMessage(LauncherI18n.tr("android.sheet.json_hint"))
            .setView(input).setNegativeButton(LauncherI18n.tr("android.cancel"),null).setPositiveButton(LauncherI18n.tr("android.sheet.validate"),(ignored,which)->{
                try {controller.apply(AndroidPlan.parse(input.getText().toString()));}
                catch(java.io.IOException error){error(LauncherI18n.trf("android.sheet.invalid", error.getMessage()));}
            }).create();host.showDialog(d,null);
    }
    private void trust(){LinearLayout form=line(false);form.setPadding(dp(20),dp(8),dp(20),0);
        EditText id=new EditText(context);id.setSingleLine();id.setHint(LauncherI18n.tr("android.sheet.author"));add(form,id,0);
        EditText key=new EditText(context);key.setSingleLine();key.setInputType(InputType.TYPE_CLASS_TEXT|InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        key.setHint(LauncherI18n.tr("android.sheet.key"));add(form,key,4);
        AlertDialog d=new AlertDialog.Builder(context).setTitle(LauncherI18n.tr("android.mod.trust")).setView(form).setNegativeButton(LauncherI18n.tr("android.cancel"),null)
            .setPositiveButton(LauncherI18n.tr("android.sheet.continue"),(ignored,which)->{String author=id.getText().toString().trim(),publicKey=key.getText().toString().trim();
                if(author.isEmpty() || !publicKey.matches("[0-9a-f]{64}")){error(LauncherI18n.tr("android.sheet.enter"));return;}
                confirm(LauncherI18n.tr("android.sheet.trust_ask"), LauncherI18n.trf("android.sheet.check_key", author, publicKey),()->controller.trust(author,publicKey));}).create();host.showDialog(d,null);
    }
}

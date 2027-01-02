package org.pal4.port;

import android.app.AlertDialog;
import android.graphics.drawable.ColorDrawable;
import android.view.Gravity;
import android.view.View;
import android.view.Window;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import java.util.function.IntConsumer;

import static android.view.ViewGroup.LayoutParams.MATCH_PARENT;
import static android.view.ViewGroup.LayoutParams.WRAP_CONTENT;

/** Launch selection only; the signed installation state is never changed here. */
final class ModLaunchSheet extends ModControls {
    private static final java.util.concurrent.ExecutorService PREVIEWS=java.util.concurrent.Executors.newSingleThreadExecutor();
    private final AlertDialog dialog;
    private final IntConsumer launch;
    private final LinearLayout content;

    ModLaunchSheet(AndroidLauncherView host, ModPresentation catalog, AndroidMods.State mod,
                   IntConsumer launch) {
        super(host);
        this.launch = launch;
        dialog = new AlertDialog.Builder(context, android.R.style.Theme_Material_Dialog_Alert).create();
        content = line(false);
        content.setBackgroundColor(bg);
        content.setPadding(dp(18), dp(8), dp(18), dp(8));
        LinearLayout heading = line(true);
        TextView title = text(LauncherI18n.tr("android.index.more"), 20, ink, true);
        share(heading, title, 0);
        TextView close = command(LauncherI18n.tr("android.close"), false, dialog::dismiss);
        fit(heading, close, 8);
        add(content, heading, 0);

        ScrollView scroll = new ScrollView(context);
        scroll.setFillViewport(false);
        LinearLayout body = line(false);
        body.setPadding(0, dp(6), 0, dp(4));
        scroll.addView(body, new ScrollView.LayoutParams(MATCH_PARENT, WRAP_CONTENT));
        put(content, scroll, MATCH_PARENT, 0, 1, 0);

        int visibleTrials=0;
        if (mod != null && !mod.trials.isEmpty()) {
            for (AndroidMods.Trial entry : mod.trials) {
                AndroidMods.Item owner=mod.installed.get(entry.owner);
                if(owner==null || !owner.enabled || !owner.verified)continue;
                if(visibleTrials++==0)add(body,text(LauncherI18n.tr("android.index.trial"),14,muted,false),0);
                boolean available = mod.trialReady(entry.slot);
                LinearLayout row = line(true);
                TextView button = command(entry.title, false, () -> choose(entry.slot));
                button.setEnabled(available);
                if (!available) button.setAlpha(.5f);
                put(row, button, dp(128), WRAP_CONTENT, 0, 0);
                if(entry.id==null && catalog!=null && !entry.preview.isEmpty()) {
                    android.graphics.Bitmap bitmap=catalog.preview(entry.preview);
                    if(bitmap!=null){android.widget.ImageView image=new android.widget.ImageView(context);image.setScaleType(android.widget.ImageView.ScaleType.CENTER_CROP);image.setImageBitmap(bitmap);if(!available)image.setAlpha(.48f);put(row,image,72,48,0,8);}
                }
                if(entry.id!=null && entry.hasPreview && available) {
                    android.widget.ImageView preview=new android.widget.ImageView(context);
                    preview.setScaleType(android.widget.ImageView.ScaleType.CENTER_CROP);
                    put(row,preview,72,48,0,8);
                    PREVIEWS.execute(() -> {try {
                        android.graphics.Bitmap bitmap=TrialBranch.preview(context,entry.owner,entry.id,mod.installed.get(entry.owner).sha256);
                        host.post(() -> {if(dialog.isShowing())preview.setImageBitmap(bitmap);else bitmap.recycle();});
                    }catch(Exception ignored){ /* unavailable/stale preview is not a launch failure */ }});
                }
                share(row, text(available ? entry.hint : LauncherI18n.trf("android.index.install", entry.owner),
                        14, available ? ink : muted, false), 12);
                add(body, row, 6);
            }
        }
        if(visibleTrials==0)
            add(body,text(LauncherI18n.tr("android.index.none"),14,muted,false),8);
        TextView safe = command(LauncherI18n.tr("android.index.safe"), false, () -> choose(-1));
        safe.setGravity(Gravity.CENTER);
        add(body, safe, 8);
    }

    private void choose(int mode) {
        dialog.dismiss();
        launch.accept(mode);
    }

    void open() {
        host.showDialog(dialog, null);
        Window window = dialog.getWindow();
        if (window == null) return;
        window.setBackgroundDrawable(new ColorDrawable(bg));
        window.setContentView(content);
        window.setLayout(MATCH_PARENT, MATCH_PARENT);
        content.setOnApplyWindowInsetsListener((view, insets) -> {
            if (android.os.Build.VERSION.SDK_INT >= 28 && insets.getDisplayCutout() != null) {
                android.view.DisplayCutout cut = insets.getDisplayCutout();
                view.setPadding(dp(18) + cut.getSafeInsetLeft(), dp(8) + cut.getSafeInsetTop(),
                    dp(18) + cut.getSafeInsetRight(), dp(8) + cut.getSafeInsetBottom());
            } else view.setPadding(dp(18), dp(8), dp(18), dp(8));
            return insets;
        });
        content.requestApplyInsets();
        AndroidLauncherView.hideSystemBars(window);
    }
}

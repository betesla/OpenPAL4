package org.pal4.port;

import android.graphics.Typeface;
import android.text.format.Formatter;
import android.view.KeyEvent;
import android.view.View;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.LinearLayout;
import android.widget.RadioButton;
import android.widget.RadioGroup;
import android.widget.TextView;

import java.util.function.Consumer;

import static android.view.ViewGroup.LayoutParams.WRAP_CONTENT;
import static org.pal4.port.GameDataDirectory.INTERNAL;
import static org.pal4.port.GameDataDirectory.SD;
import static org.pal4.port.LauncherUi.*;

/** Selection is provisional until the player confirms the final action. */
final class ImportGuide extends LauncherSheet {
    static final class Choice {
        final String storage;
        final boolean savesOnly, steam, include;
        Choice(String storage, boolean savesOnly, boolean steam, boolean include) {
            this.storage = storage;
            this.savesOnly = savesOnly;
            this.steam = steam;
            this.include = include;
        }
    }

    private final long internalBytes, sdBytes;
    private String storage;
    private boolean savesOnly, steam, include, choosingMethod;
    private Consumer<Choice> onImport;
    private Consumer<String> onStorage;
    private Button importSaves, export;
    private LinearLayout saveActions;

    ImportGuide(AndroidLauncherView host, String selected, long internal, long sd) {
        super(host);
        storage = selected;
        internalBytes = internal;
        sdBytes = sd;
    }

    void chooseStorage(Consumer<String> onSelect) {
        onStorage = onSelect;
        storagePage();
        open();
    }

    void showImport(Consumer<Choice> accept, Consumer<String> onExport) {
        onStorage = null;
        savesOnly = false;
        steam = BuildConfig.STEAM_DATA;
        include = false;
        onImport = accept;
        importSaves = action(LauncherI18n.tr("android.data.import_saves"), false);
        importSaves.setOnClickListener(v -> openImport(true));
        export = action(LauncherI18n.tr("android.data.export_saves"), false);
        export.setOnClickListener(v -> {
            dialog.dismiss();
            onExport.accept(storage);
        });
        saveActions = row();
        saveActions.addView(title(LauncherI18n.tr("android.data.saves"), 16));
        weight(saveActions, importSaves, 16);
        weight(saveActions, export, 10);
        dialog.setOnKeyListener((window, key, event) -> {
            if ((key != KeyEvent.KEYCODE_BACK && key != KeyEvent.KEYCODE_BUTTON_B) || !choosingMethod)
                return false;
            if (event.getAction() == KeyEvent.ACTION_UP) storagePage();
            return true;
        });
        storagePage();
        open();
    }

    private void page(boolean method) {
        choosingMethod = method;
        body.removeAllViews();
        scroll.scrollTo(0, 0);
        heading.setText(onStorage != null ? LauncherI18n.tr("android.data.location") : method ? LauncherI18n.tr("android.data.method") : LauncherDataButton.titleLabel());
        detail.setText(method ? LauncherDataButton.volumeLabel(storage) : "");
        back.setText(method ? LauncherI18n.tr("android.data.back") : LauncherI18n.tr("android.data.cancel"));
        back.setOnClickListener(v -> {
            include = false;
            if (method) storagePage();
            else dialog.dismiss();
        });
    }

    private RadioButton option(RadioGroup group, String text, boolean enabled, boolean chosen, Runnable click) {
        RadioButton button = new RadioButton(context);
        button.setId(View.generateViewId());
        button.setText(text);
        button.setTextSize(15);
        button.setMinHeight(dp(48));
        button.setPaddingRelative(dp(5), dp(6), dp(6), dp(6));
        button.setEnabled(enabled);
        Runnable repaint = () -> {
            LauncherUi.Palette p = host.palette();
            int stroke = button.isChecked() || button.hasFocus() ? p.ACCENT : p.BORDER;
            button.setBackground(host.panel(button.isChecked() ? p.BACKGROUND : p.PANEL, stroke,
                button.hasFocus() ? 2 : 1));
            button.setTextColor(!enabled ? p.MUTED : button.isChecked() ? p.ACCENT : p.TEXT);
            button.setButtonTintList(android.content.res.ColorStateList.valueOf(!enabled ? p.BORDER :
                button.isChecked() ? p.ACCENT : p.MUTED));
        };
        host.bindPalette(button, repaint);
        button.setOnCheckedChangeListener((v, checked) -> repaint.run());
        button.setOnFocusChangeListener((v, focused) -> repaint.run());
        RadioGroup.LayoutParams lp = new RadioGroup.LayoutParams(0, WRAP_CONTENT, 1);
        if (group.getChildCount() > 0) lp.setMarginStart(dp(10));
        group.addView(button, lp);
        if (chosen) group.check(button.getId());
        button.setOnClickListener(v -> click.run());
        return button;
    }

    private RadioGroup choices(String label) {
        RadioGroup group = new RadioGroup(context);
        group.setOrientation(LinearLayout.HORIZONTAL);
        if (label == null) add(body, group, 2);
        else {
            LinearLayout line = row();
            line.addView(muted(label));
            weight(line, group, 12);
            add(body, line, body.getChildCount() == 0 ? 0 : 6);
        }
        return group;
    }

    private void volume(RadioGroup group, String location, long bytes, TextView hint) {
        String free = bytes < 0 ? LauncherI18n.tr("android.data.unavailable") : LauncherI18n.trf("android.data.free", Formatter.formatShortFileSize(context, bytes));
        option(group, LauncherDataButton.volumeLabel(location) + "\n" + free, bytes >= 0, location.equals(storage), () -> {
            storage = location;
            updateHint(hint);
        });
    }

    private void updateHint(TextView hint) {
        long space = SD.equals(storage) ? sdBytes : internalBytes;
        primary.setEnabled(space >= 0);
        if (export != null) {
            importSaves.setEnabled(space >= 0);
            export.setEnabled(space >= 0);
        }
        if (space < 0) hint.setText(LauncherI18n.tr("android.data.removed"));
        else if (onStorage != null) hint.setText(LauncherI18n.tr("android.data.switch"));
        else hint.setText(LauncherI18n.trf("android.data.target", LauncherDataButton.volumeLabel(storage)));
    }

    private void storagePage() {
        include = false;
        page(false);
        TextView hint = host.label("", 15, p -> p.TEXT);
        RadioGroup group = choices(null);
        volume(group, INTERNAL, internalBytes, hint);
        volume(group, SD, sdBytes, hint);
        add(body, hint, 14);
        if (onStorage != null) {
            add(body, muted(LauncherI18n.tr("android.data.independent")), 6);
        } else {
            add(body, saveActions, 14);
            add(body, muted(LauncherI18n.tr("android.data.format")), 6);
        }
        primary.setText(onStorage != null ? LauncherI18n.tr("android.data.use") : BuildConfig.STEAM_DATA ? LauncherI18n.tr("android.data.download") : LauncherI18n.tr("android.data.import"));
        updateHint(hint);
        primary.setOnClickListener(v -> {
            if (onStorage == null) openImport(false);
            else { dialog.dismiss(); onStorage.accept(storage); }
        });
    }

    private void openImport(boolean only) {
        savesOnly = only;
        steam = only || BuildConfig.STEAM_DATA;
        methodPage();
    }

    private void methodPage() {
        page(true);
        RadioGroup content = choices(LauncherI18n.tr("android.data.content"));
        option(content, LauncherI18n.tr("android.data.game"), true, !savesOnly, () -> selectContent(false));
        option(content, LauncherI18n.tr("android.data.only"), true, savesOnly, () -> selectContent(true));

        RadioGroup source = choices(LauncherI18n.tr("android.data.source"));
        TextView[] steps = new TextView[3];
        CheckBox extra = host.checkBox("", include);
        extra.setOnCheckedChangeListener((v, checked) -> include = checked);
        boolean canSteam = savesOnly || BuildConfig.STEAM_DATA;
        option(source, !canSteam ? LauncherI18n.tr("android.data.disabled") : savesOnly ? LauncherI18n.tr("android.data.cloud") : LauncherI18n.tr("android.data.from"),
            canSteam, steam, () -> selectSource(true, steps, extra));
        option(source, LauncherI18n.tr("android.data.file"), true, !steam, () -> selectSource(false, steps, extra));
        for (int i = 0; i < steps.length; i++) {
            LinearLayout line = row();
            TextView number = accent("0" + (i + 1), 13);
            number.setTypeface(Typeface.DEFAULT_BOLD);
            line.addView(number);
            steps[i] = host.label("", 14, p -> p.TEXT);
            weight(line, steps[i], 10);
            add(body, line, i == 0 ? 8 : 2);
        }
        add(body, extra, 0);
        explain(steps, extra);
        primary.setOnClickListener(v -> {
            Choice choice = new Choice(storage, savesOnly, steam, include);
            include = false;
            dialog.dismiss();
            onImport.accept(choice);
        });
    }

    private void selectContent(boolean only) {
        if (savesOnly == only) return;
        savesOnly = only;
        if (!BuildConfig.STEAM_DATA) steam = only;
        include = false;
        methodPage();
    }

    private void selectSource(boolean useSteam, TextView[] steps, CheckBox extra) {
        if (steam != useSteam) {
            steam = useSteam;
            include = false;
            extra.setChecked(false);
        }
        explain(steps, extra);
    }

    private void explain(TextView[] steps, CheckBox extra) {
        String suffix = savesOnly ? ".pal4save" : ".pal4data";
        String target = LauncherDataButton.volumeLabel(storage);
        if (steam) {
            steps[0].setText(savesOnly ? LauncherI18n.tr("android.data.sync") : LauncherI18n.tr("android.data.account"));
            steps[1].setText(LauncherI18n.tr("android.data.login_hint"));
            steps[2].setText(savesOnly ? LauncherI18n.trf("android.data.cloud_hint", target) :
                LauncherI18n.trf("android.data.resume", target));
            primary.setText(LauncherI18n.tr("android.data.login"));
        } else {
            steps[0].setText(LauncherI18n.trf("android.data.generate", suffix));
            steps[1].setText(LauncherI18n.tr("android.data.transfer"));
            steps[2].setText(LauncherI18n.trf("android.data.select", suffix, target));
            primary.setText(LauncherI18n.tr("android.data.choose"));
        }
        boolean steamSavesOnly = savesOnly && steam;
        if (steamSavesOnly) {
            include = false;
            extra.setChecked(false);
            extra.setVisibility(View.GONE);
        } else {
            extra.setVisibility(View.VISIBLE);
            extra.setText(savesOnly ? LauncherI18n.tr("android.data.overwrite") :
                steam ? LauncherI18n.tr("android.data.include_cloud") : LauncherI18n.tr("android.data.include_local"));
        }
    }
}

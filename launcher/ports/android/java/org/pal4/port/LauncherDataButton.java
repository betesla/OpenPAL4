package org.pal4.port;

import android.content.res.ColorStateList;
import android.graphics.Typeface;
import android.view.Gravity;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

import static android.view.ViewGroup.LayoutParams.WRAP_CONTENT;

/** One focus target for touch, TalkBack and gamepad; the current volume owns the status. */
final class LauncherDataButton extends LinearLayout {
    static String titleLabel() { return LauncherI18n.tr("android.data.title"); }
    static String volumeLabel(String location) {
        return GameDataDirectory.SD.equals(location) ? LauncherI18n.tr("android.data.sd") : LauncherI18n.tr("android.data.internal");
    }
    private final AndroidLauncherView host;
    private final LinearLayout copy, labels;
    private final TextView title, hint, status, arrow;
    private boolean ready, waiting;

    LauncherDataButton(AndroidLauncherView host, Runnable open) {
        super(host.getContext());
        this.host = host;
        setGravity(Gravity.CENTER_VERTICAL);
        setPadding(host.dp(14), host.dp(9), host.dp(14), host.dp(9));
        setMinimumHeight(host.dp(LauncherUi.homeItem(LauncherUi.Slot.DATA).height / 2));
        setFocusable(true);
        setOnClickListener(v -> open.run());
        setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        copy = new LinearLayout(getContext());
        copy.setGravity(Gravity.CENTER_VERTICAL);
        copy.setDuplicateParentStateEnabled(true);
        addView(copy, new LayoutParams(0, WRAP_CONTENT, 1));
        labels = new LinearLayout(getContext());
        labels.setOrientation(VERTICAL);
        labels.setDuplicateParentStateEnabled(true);
        title = text(17);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        title.setText(titleLabel());
        hint = text(13);
        hint.setText(BuildConfig.STEAM_DATA ? LauncherI18n.tr("android.data.steam") : LauncherI18n.tr("android.data.local"));
        labels.addView(title);
        labels.addView(hint);
        copy.addView(labels, new LayoutParams(0, WRAP_CONTENT, 2));
        status = text(14);
        status.setGravity(Gravity.END);
        copy.addView(status, new LayoutParams(0, WRAP_CONTENT, 3));
        arrow = text(23);
        arrow.setText("›");
        arrow.setPaddingRelative(host.dp(12), 0, 0, 0);
        addView(arrow);
        host.bindPalette(this, () -> {
            LauncherUi.Palette p = host.palette();
            setBackground(host.buttonBackground(host.panel(p.PANEL, p.BORDER, 1),
                host.panel(p.HOVER, p.ACCENT, 2), p.ACCENT));
            title.setTextColor(ink(p.TEXT));
            hint.setTextColor(ink(p.MUTED));
            arrow.setTextColor(ink(p.MUTED));
            tintStatus();
        });
    }

    @Override public CharSequence getAccessibilityClassName() { return Button.class.getName(); }

    void setCompact(boolean compact) {
        copy.setOrientation(compact ? VERTICAL : HORIZONTAL);
        labels.setLayoutParams(new LayoutParams(compact ? LayoutParams.MATCH_PARENT : 0, WRAP_CONTENT, compact ? 0 : 2));
        status.setLayoutParams(new LayoutParams(compact ? LayoutParams.MATCH_PARENT : 0, WRAP_CONTENT, compact ? 0 : 3));
        status.setGravity(compact ? Gravity.START : Gravity.END);
        status.setPadding(0, compact ? host.dp(5) : 0, 0, 0);
    }

    private TextView text(int size) {
        TextView view = new TextView(getContext());
        view.setTextSize(size);
        view.setDuplicateParentStateEnabled(true);
        view.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        return view;
    }

    private ColorStateList ink(int normal) {
        LauncherUi.Palette p = host.palette();
        return new ColorStateList(new int[][]{{-android.R.attr.state_enabled}, {android.R.attr.state_pressed},
            {android.R.attr.state_focused}, {}}, new int[]{p.MUTED, p.ON_HOVER, p.ON_HOVER, normal});
    }

    private void tintStatus() {
        LauncherUi.Palette p = host.palette();
        status.setTextColor(ink(waiting ? p.MUTED : ready ? p.ACCENT : p.WARNING));
    }

    void render(String volume, String error, Integer percent, boolean exporting) {
        String state;
        if (percent != null) state = (exporting ? LauncherI18n.tr("android.data.exporting") : LauncherI18n.tr("android.data.importing")) + (percent < 0 ? "…" : " " + percent + "%");
        else if (error == null) state = LauncherI18n.tr("android.data.checking");
        else if (error.isEmpty()) state = LauncherI18n.tr("import.ready");
        else if (error.equals(LauncherI18n.tr("import.not_imported_yet"))) state = LauncherI18n.tr("android.data.missing");
        else state = error;
        String line = LauncherDataButton.volumeLabel(volume) + "  ·  " + state;
        if (line.contentEquals(status.getText())) return;
        waiting = percent != null || error == null;
        ready = "".equals(error);
        status.setText(line);
        tintStatus();
        setContentDescription(titleLabel() + "，" + hint.getText() + "，" + line);
    }
}

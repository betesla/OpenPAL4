package org.pal4.port;

import android.app.Activity;
import android.app.Dialog;
import android.content.res.ColorStateList;
import android.graphics.Color;
import android.graphics.Insets;
import android.graphics.Typeface;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.os.Build;
import android.text.Editable;
import android.text.InputFilter;
import android.text.InputType;
import android.text.TextWatcher;
import android.view.Gravity;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.util.function.Consumer;

import static android.view.ViewGroup.LayoutParams.MATCH_PARENT;
import static android.view.ViewGroup.LayoutParams.WRAP_CONTENT;

/** Edits one feedback field only. The game retains ownership of the draft and submission. */
final class FeedbackTextDialog extends Dialog implements View.OnAttachStateChangeListener {
    private static final int PANEL = 0xff202024, TILE = 0xff353438, EDGE = 0xff4a494d;
    private static final int TEXT = 0xfff3f1ee, MUTED = 0xffb4b2b8, GOLD = 0xffe9ce9c, INK = 0xff29272d;
    private static final String[] TITLES = {"", "昵称", "问题描述", "标记说明"};
    private static final int[] LIMITS = {0, 64, 4000, 256};

    private final EditText input;
    private final View ownerView;
    private Consumer<String> callback;
    private String result; // null cancels; an empty string explicitly clears the field.

    static void show(Activity owner, int field, String initial, Consumer<String> finish) {
        owner.runOnUiThread(() -> {
            if (field < 1 || field >= LIMITS.length || owner.isFinishing() || owner.isDestroyed()) {
                finish.accept(null);
                return;
            }
            FeedbackTextDialog dialog = new FeedbackTextDialog(owner, field, initial, finish);
            try {
                dialog.show();
            } catch (WindowManager.BadTokenException gone) {
                dialog.deliver();
            }
        });
    }

    private void deliver() {
        ownerView.removeOnAttachStateChangeListener(this);
        Consumer<String> finish = callback;
        callback = null;
        if (finish != null) finish.accept(result);
    }

    private FeedbackTextDialog(Activity owner, int field, String initial, Consumer<String> finish) {
        super(owner, android.R.style.Theme_Material_NoActionBar);
        setOwnerActivity(owner);
        ownerView = owner.getWindow().getDecorView();
        callback = finish;
        setOnDismissListener(ignored -> deliver());
        Window window = getWindow();
        window.setBackgroundDrawable(new ColorDrawable(Color.TRANSPARENT));
        window.addFlags(WindowManager.LayoutParams.FLAG_DIM_BEHIND);
        window.setDimAmount(.63f);
        window.setLayout(MATCH_PARENT, MATCH_PARENT);
        window.setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE |
            WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE);

        FrameLayout backdrop = new FrameLayout(getContext());
        if (Build.VERSION.SDK_INT >= 30) {
            window.setDecorFitsSystemWindows(false);
            backdrop.setOnApplyWindowInsetsListener((v, insets) -> {
                Insets area = insets.getInsets(WindowInsets.Type.ime() | WindowInsets.Type.systemBars()
                    | WindowInsets.Type.displayCutout());
                v.setPadding(area.left, area.top, area.right, area.bottom);
                return insets;
            });
        }
        final int limit = LIMITS[field];
        final boolean single = field == 1;
        LinearLayout toolbar = new LinearLayout(getContext());
        toolbar.setGravity(Gravity.CENTER_VERTICAL);
        TextView title = label(TITLES[field], 17, TEXT);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        toolbar.addView(title, new LinearLayout.LayoutParams(0, WRAP_CONTENT, 1));
        TextView counter = label("", 13, MUTED);
        counter.setPadding(0, 0, dp(10), 0);
        toolbar.addView(counter, WRAP_CONTENT, MATCH_PARENT);
        TextView cancel = action("取消", TILE, TEXT);
        cancel.setOnClickListener(v -> cancel());
        toolbar.addView(cancel, dp(58), MATCH_PARENT);
        TextView done = action("完成", GOLD, INK);
        LinearLayout.LayoutParams doneParams = new LinearLayout.LayoutParams(dp(64), MATCH_PARENT);
        doneParams.leftMargin = dp(8);
        toolbar.addView(done, doneParams);

        input = new EditText(getContext());
        input.setContentDescription(TITLES[field]);
        input.setInputType(InputType.TYPE_CLASS_TEXT | (single ? 0 : InputType.TYPE_TEXT_FLAG_MULTI_LINE));
        input.setSingleLine(single);
        input.setImeOptions(EditorInfo.IME_FLAG_NO_EXTRACT_UI | EditorInfo.IME_FLAG_NO_FULLSCREEN |
            (single ? EditorInfo.IME_ACTION_DONE : EditorInfo.IME_ACTION_NONE));
        input.setGravity(Gravity.START | (single ? Gravity.CENTER_VERTICAL : Gravity.TOP));
        input.setTextSize(16);
        input.setTextColor(TEXT);
        input.setHighlightColor(0x777d693f);
        input.setBackground(shape(0xff1a1a1d, EDGE));
        input.setVerticalScrollBarEnabled(!single);
        input.setPadding(dp(12), dp(6), dp(12), dp(6));
        input.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int start, int count, int after) {}
            @Override public void onTextChanged(CharSequence s, int start, int before, int count) {}
            @Override public void afterTextChanged(Editable s) {
                int length = Character.codePointCount(s, 0, s.length());
                counter.setText(length + " / " + limit);
                counter.setTextColor(length <= limit ? MUTED : 0xffffb2a2);
                done.setEnabled(length <= limit);
                done.setAlpha(done.isEnabled() ? 1f : .45f);
            }
        });
        // Do not silently shorten an existing draft. The user can select and
        // replace any range, including the entire value, with an empty string.
        String original = initial == null ? "" : initial;
        input.setText(single ? singleLine(original) : original);
        input.setSelection(input.length());
        input.setFilters(new InputFilter[]{limitText(limit, single)});
        done.setOnClickListener(v -> {
            result = input.getText().toString();
            dismiss();
        });
        if (single) input.setOnEditorActionListener((v, action, event) -> {
            if (action != EditorInfo.IME_ACTION_DONE) return false;
            if (done.isEnabled()) done.performClick();
            return true;
        });

        // Only the EditText scrolls. On short landscape windows, put the
        // actions beside it so that even a tall IME cannot scroll Done away.
        LinearLayout card = new LinearLayout(getContext()) {
            @Override protected void onMeasure(int widthSpec, int heightSpec) {
                int w = Math.min(MeasureSpec.getSize(widthSpec), dp(640));
                int h = Math.min(MeasureSpec.getSize(heightSpec), dp(single ? 132 : field == 2 ? 296 : 208));
                boolean shortRow = h < dp(100) && w >= dp(400);
                setOrientation(shortRow ? HORIZONTAL : VERTICAL);
                int padding = dp(h < dp(136) ? 8 : 14);
                setPadding(padding, padding, padding, padding);
                title.setVisibility(shortRow ? GONE : VISIBLE);
                LinearLayout.LayoutParams top = (LinearLayout.LayoutParams)toolbar.getLayoutParams();
                top.width = shortRow ? WRAP_CONTENT : MATCH_PARENT;
                top.height = Math.max(1, Math.min(dp(42), h - padding * 2));
                LinearLayout.LayoutParams editor = (LinearLayout.LayoutParams)input.getLayoutParams();
                editor.width = shortRow ? 0 : MATCH_PARENT;
                editor.height = shortRow ? MATCH_PARENT : 0;
                editor.leftMargin = shortRow ? dp(8) : 0;
                editor.topMargin = shortRow ? 0 : dp(8);
                super.onMeasure(MeasureSpec.makeMeasureSpec(w, MeasureSpec.EXACTLY),
                    MeasureSpec.makeMeasureSpec(h, MeasureSpec.EXACTLY));
            }
        };
        card.setGravity(Gravity.CENTER_VERTICAL);
        card.setBackground(shape(PANEL, EDGE));
        card.addView(toolbar);
        card.addView(input, new LinearLayout.LayoutParams(MATCH_PARENT, 0, 1));
        FrameLayout.LayoutParams params = new FrameLayout.LayoutParams(WRAP_CONTENT, WRAP_CONTENT, Gravity.CENTER);
        params.setMargins(dp(8), dp(4), dp(8), dp(4));
        backdrop.addView(card, params);
        setContentView(backdrop);
        input.requestFocus();
        ownerView.addOnAttachStateChangeListener(this);
    }

    @Override public void onViewAttachedToWindow(View view) {}
    @Override public void onViewDetachedFromWindow(View view) { dismiss(); }

    @Override public void onWindowFocusChanged(boolean focused) {
        super.onWindowFocusChanged(focused);
        if (focused && input.hasFocus()) input.post(() -> {
            if (!isShowing() || !input.hasWindowFocus()) return;
            InputMethodManager ime = getContext().getSystemService(InputMethodManager.class);
            if (ime != null) ime.showSoftInput(input, InputMethodManager.SHOW_IMPLICIT);
        });
    }

    private static String singleLine(String text) {
        return text.replace("\r\n", " ").replace('\r', ' ').replace('\n', ' ');
    }

    private static InputFilter limitText(int limit, boolean single) {
        // Android's LengthFilter counts UTF-16 units. Match the feedback
        // model's Unicode code points and keep IME spans when no edit is needed.
        return (source, start, end, dest, from, to) -> {
            if (start == end) return null;
            int available = limit - Character.codePointCount(dest, 0, from)
                - Character.codePointCount(dest, to, dest.length());
            if (available <= 0) return "";
            if (single) {
                for (int i = start; i < end; i++) {
                    if (source.charAt(i) == '\r' || source.charAt(i) == '\n') {
                        String line = singleLine(source.subSequence(start, end).toString());
                        return line.substring(0, line.offsetByCodePoints(0,
                            Math.min(available, line.codePointCount(0, line.length()))));
                    }
                }
            }
            if (Character.codePointCount(source, start, end) <= available) return null;
            return source.subSequence(start, Character.offsetByCodePoints(source, start, available));
        };
    }

    private int dp(int n) { return Math.round(n * getContext().getResources().getDisplayMetrics().density); }

    private GradientDrawable shape(int fill, int edge) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(fill);
        d.setCornerRadius(dp(10));
        if (edge != 0) d.setStroke(dp(1), edge);
        return d;
    }

    private TextView label(String value, int size, int color) {
        TextView label = new TextView(getContext());
        label.setText(value);
        label.setTextSize(size);
        label.setTextColor(color);
        label.setGravity(Gravity.CENTER);
        label.setIncludeFontPadding(false);
        return label;
    }

    private TextView action(String name, int fill, int color) {
        TextView button = label(name, 15, color);
        button.setFocusable(true);
        button.setBackground(new RippleDrawable(ColorStateList.valueOf(0x32ffffff), shape(fill, 0), null));
        return button;
    }
}

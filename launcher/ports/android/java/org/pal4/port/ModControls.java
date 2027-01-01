package org.pal4.port;

import android.content.Context;
import android.graphics.*;
import android.graphics.drawable.*;
import android.content.res.ColorStateList;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.*;

import static android.view.ViewGroup.LayoutParams.MATCH_PARENT;
import static android.view.ViewGroup.LayoutParams.WRAP_CONTENT;

/** Touch controls for the landscape manager. The launcher owns light/dark selection. */
class ModControls {
    final AndroidLauncherView host;
    final Context context;
    final boolean light;
    final int bg, rail, panel, edge, ink, muted, gold, onGold, accentPanel, danger, good;
    final boolean compact;

    ModControls(AndroidLauncherView launcher) {
        host = launcher;
        context = host.getContext();
        light = Color.red(host.palette().BACKGROUND) > 128;
        bg = light ? 0xfff5f4f0 : 0xff11151c;
        rail = light ? 0xfffcfbf8 : 0xff171c24;
        panel = light ? Color.WHITE : 0xff202732;
        edge = light ? 0xffdcdad4 : 0xff34404e;
        ink = light ? 0xff202733 : 0xfff3f4f5;
        muted = light ? 0xff576371 : 0xffb3bfce;
        gold = light ? 0xff86570f : 0xffefc584;
        onGold = light ? Color.WHITE : 0xff2a2011;
        accentPanel = light ? 0xfff5e8ce : 0xff38332c;
        danger = light ? 0xffb13730 : 0xffff9b90;
        good = light ? 0xff116849 : 0xff73d9b9;
        compact = host.getWidth() - host.getPaddingLeft() - host.getPaddingRight() < dp(690)
            || context.getResources().getConfiguration().fontScale > 1.2f;
    }

    int dp(int n) { return host.dp(n); }

    LinearLayout line(boolean row) {
        LinearLayout box = new LinearLayout(context);
        box.setOrientation(row ? LinearLayout.HORIZONTAL : LinearLayout.VERTICAL);
        if (row) box.setGravity(Gravity.CENTER_VERTICAL);
        return box;
    }

    void put(LinearLayout box, View v, int w, int h, float weight, int gap) {
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(
            w > 0 ? dp(w) : w, h > 0 ? dp(h) : h, weight);
        if (box.getOrientation() == LinearLayout.HORIZONTAL) p.setMarginStart(dp(gap));
        else p.topMargin = dp(gap);
        box.addView(v,p);
    }

    void add(LinearLayout box, View v, int gap) { put(box, v, MATCH_PARENT, WRAP_CONTENT, 0, gap); }
    void share(LinearLayout box, View v, int gap) { put(box, v, 0, WRAP_CONTENT, 1, gap); }
    void fit(LinearLayout box, View v, int gap) { put(box, v, WRAP_CONTENT, WRAP_CONTENT, 0, gap); }

    TextView text(String value, int sp, int color, boolean bold) {
        TextView v = new TextView(context);
        v.setTextSize(TypedValue.COMPLEX_UNIT_SP, sp);
        v.setTextColor(color);
        v.setIncludeFontPadding(false);
        v.setText(value);
        if (bold) v.setTypeface(Typeface.DEFAULT_BOLD);
        return v;
    }

    GradientDrawable surface(int fill, int stroke, int radius) {
        GradientDrawable shape = new GradientDrawable();
        shape.setCornerRadius(dp(radius));
        shape.setColor(fill);
        if (stroke != 0) shape.setStroke(Math.max(1,dp(1)),stroke);
        return shape;
    }

    void press(View v, Runnable action) {
        v.setClickable(true);
        v.setFocusable(true);
        v.setOnClickListener(view -> action.run());
        v.setForeground(new RippleDrawable(ColorStateList.valueOf(light ? 0x22000000 : 0x33ffffff),
                null, surface(Color.WHITE,0,10)));
    }

    TextView command(String label, boolean primary, Runnable action) {
        TextView v = text(label, 15, primary ? onGold : ink, true);
        v.setGravity(Gravity.CENTER);
        v.setPadding(dp(compact ? 9 : 15),dp(8),dp(compact ? 9 : 15),dp(8));
        v.setMinHeight(dp(48));
        v.setMinWidth(dp(48));
        v.setBackground(surface(primary ? gold : panel, primary ? 0 : edge, 9));
        v.setAccessibilityDelegate(new View.AccessibilityDelegate() {
            @Override public void onInitializeAccessibilityNodeInfo(View view, android.view.accessibility.AccessibilityNodeInfo info) {
                super.onInitializeAccessibilityNodeInfo(view, info);
                info.setClassName(Button.class.getName());
            }
        });
        press(v, action);
        return v;
    }

    void icon(TextView target, String name) {
        target.setCompoundDrawablePadding(dp(8));
        target.setCompoundDrawablesRelativeWithIntrinsicBounds(new Glyph(name, target.getCurrentTextColor(), dp(21)), null, null, null);
    }

    private static final class Glyph extends Drawable {
        final Paint pen = new Paint(Paint.ANTI_ALIAS_FLAG);
        final String type;
        final int size;
        Glyph(String type, int color, int size) {
            this.type=type; this.size=size;
            pen.setStyle(Paint.Style.STROKE);
            pen.setColor(color);
            pen.setStrokeWidth(1.8f);
            pen.setStrokeCap(Paint.Cap.ROUND);
            pen.setStrokeJoin(Paint.Join.ROUND);
        }
        @Override public int getIntrinsicWidth(){ return size; }
        @Override public int getIntrinsicHeight(){ return size; }
        @Override public void setAlpha(int alpha){ pen.setAlpha(alpha); }
        @Override public void setColorFilter(ColorFilter filter){ pen.setColorFilter(filter); }
        @Override public int getOpacity(){ return PixelFormat.TRANSLUCENT; }
        @Override public void draw(Canvas c) {
            c.save();
            c.translate(getBounds().left,getBounds().top);
            c.scale(size/24f,size/24f);
            switch(type) {
                case "back":
                    c.drawLine(4,12,21,12,pen); c.drawLine(4,12,11,5,pen); c.drawLine(4,12,11,19,pen); break;
                case "check":
                    c.drawRoundRect(3,3,21,21,4,4,pen);
                    c.drawLine(7,12,10.5f,15.5f,pen); c.drawLine(10.5f,15.5f,17,9,pen); break;
                case "catalog":
                    for(int x : new int[]{3,14}) for(int y : new int[]{3,14})
                        c.drawRoundRect(x,y,x+7,y+7,1.5f,1.5f,pen);
                    break;
                case "import":
                    c.drawLine(12,3,12,15,pen); c.drawLine(7,10,12,15,pen); c.drawLine(17,10,12,15,pen);
                    c.drawLine(4,15,4,20,pen); c.drawLine(20,15,20,20,pen); c.drawLine(4,20,20,20,pen); break;
                case "layers":
                    Path path = new Path();
                    path.moveTo(2,8); path.lineTo(12,3); path.lineTo(22,8); path.lineTo(12,13); path.close();
                    c.drawPath(path,pen);
                    for (int y : new int[]{12,16}) {c.drawLine(2,y,12,y+5,pen);c.drawLine(12,y+5,22,y,pen);}
                    break;
                case "play":
                    Path triangle = new Path();
                    triangle.moveTo(6,4); triangle.lineTo(19,12); triangle.lineTo(6,20); triangle.close();
                    pen.setStyle(Paint.Style.FILL); c.drawPath(triangle,pen); break;
            }
            c.restore();
        }
    }

    /** Focus on the in-game model, excluding HUD edges. Source pixels stay in private APK assets. */
    View picture(Bitmap bitmap, String caption, Runnable action) {
        FrameLayout card = new FrameLayout(context);
        card.setBackground(surface(accentPanel,0,10));
        card.setClipToOutline(true);
        if (bitmap != null) {
            ImageView view = new ImageView(context) {
                @Override protected void onSizeChanged(int w,int h,int oldWidth,int oldHeight) {
                    super.onSizeChanged(w,h,oldWidth,oldHeight);
                    // Keep the HUD outside the preview, and the model to the
                    // right of the caption even on a short, wide screen.
                    float bw = bitmap.getWidth(), bh = bitmap.getHeight();
                    float scale = caption == null ? Math.max(w/(bw*.24f),h/(bh*.31f))
                        : Math.max(w/(bw*.57f),h/(bh*.61f));
                    Matrix crop = new Matrix();
                    crop.setScale(scale,scale);
                    crop.postTranslate((caption == null ? .5f : .67f)*w - bw*scale*.5f,
                        .5f*h - bh*scale*(caption == null ? .545f : .63f));
                    setImageMatrix(crop);
                }
            };
            view.setImageBitmap(bitmap);
            view.setScaleType(ImageView.ScaleType.MATRIX);
            card.addView(view,new FrameLayout.LayoutParams(MATCH_PARENT,MATCH_PARENT));
        }
        if (caption != null) {
            TextView title = text(caption,16,Color.WHITE,true);
            title.setGravity(Gravity.CENTER_VERTICAL);
            title.setPadding(dp(12),0,dp(8),0);
            title.setBackground(new GradientDrawable(GradientDrawable.Orientation.LEFT_RIGHT,
                new int[]{0xeb101721,0x40101721,0x00101721}));
            icon(title,"play");
            card.addView(title, new FrameLayout.LayoutParams(MATCH_PARENT,MATCH_PARENT));
            card.setContentDescription(caption);
        }
        if (action != null) press(card,action);
        return card;
    }
}

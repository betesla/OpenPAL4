package org.pal4.port;

import android.app.Activity;
import android.graphics.Canvas;
import android.os.Build;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.widget.FrameLayout;
import java.util.ArrayList;

// Each circle is a separate sibling of SDL's surface. Android can split the
// pointers, so holding an action does not swallow a subsequent stick contact.
final class VirtualPadOverlay {
    private static final int COMBO = 4, SELECTOR = 5; // AndroidVirtualPad::Page
    interface Input { void send(int generation, String action, boolean down); }
    private final VirtualPadLayout layout;
    private final FrameLayout parent;
    private final Input input;
    private final ArrayList<Control> controls = new ArrayList<>();
    private int page, generation;
    private boolean active, jump;

    VirtualPadOverlay(Activity activity, VirtualPadLayout layout, Input input) {
        this.layout=layout;
        this.input=input;
        parent=activity.findViewById(android.R.id.content);
        parent.setMotionEventSplittingEnabled(true);
        parent.addOnLayoutChangeListener((v,l,t,r,b,ol,ot,or,ob) -> {
            if(r-l!=or-ol || b-t!=ob-ot) position();
        });
    }

    void show(int page, int generation, boolean jump, int hint) {
        if(this.generation!=generation || this.page!=page) {
            for(Control c:controls){c.release();parent.removeView(c);}
            controls.clear();
            this.page=page;
            this.generation=generation;
            // Space must not accidentally confirm an attack or cover a selector.
            int mode=(page==COMBO || page==SELECTOR)?VirtualPadLayout.COMBAT:page;
            // A selector normally uses direct touch. Only show the small navigation
            // subset when the user has opted into battle direction buttons.
            boolean navigate=page==SELECTOR && layout.buttons(mode).stream().anyMatch(b->VirtualPadLayout.isDirection(b.action));
            if(page!=0)for(VirtualPadLayout.Button b:layout.buttons(mode)){
                if(mode==VirtualPadLayout.COMBAT && ((page==COMBO) != "space".equals(b.action)))continue;
                if(page==SELECTOR && (!navigate || !(VirtualPadLayout.isDirection(b.action) ||
                    "a".equals(b.action) || "b".equals(b.action) || "enter".equals(b.action) || "esc".equals(b.action))))continue;
                Control c=new Control(b);
                controls.add(c);
                // Keep the debug menu, frame counter and story controls on top.
                parent.addView(c,Math.min(controls.size(),parent.getChildCount()),
                    new FrameLayout.LayoutParams(1,1,Gravity.TOP|Gravity.LEFT));
            }
            position();
        }
        // Keep the existing view, touch ownership and user-selected layout intact.
        if(page==VirtualPadLayout.FIELD)for(Control c:controls){
            if("space".equals(c.action))c.setInteractionHint(hint);
        }
        this.jump=jump;
        sync();
    }
    void setActive(boolean active){this.active=active;sync();}
    private void sync(){
        for(Control c:controls){
            boolean visible=active && (jump || !"jump".equals(c.button.action));
            if(!visible)c.release();
            c.setVisibility(visible?View.VISIBLE:View.GONE);
        }
    }
    private void position(){
        int left=0,right=0,top=0,bottom=0;
        WindowInsets insets=parent.getRootWindowInsets();
        if(Build.VERSION.SDK_INT>=28 && insets!=null && insets.getDisplayCutout()!=null){
            android.view.DisplayCutout cut=insets.getDisplayCutout();
            left=cut.getSafeInsetLeft(); right=cut.getSafeInsetRight();
            top=cut.getSafeInsetTop(); bottom=cut.getSafeInsetBottom();
        }
        float w=parent.getWidth()-left-right,h=parent.getHeight()-top-bottom;
        if(w<=0 || h<=0)return;
        for(Control c:controls){
            int d=Math.max(1,Math.round(2*c.button.radius(w,h)));
            FrameLayout.LayoutParams lp=(FrameLayout.LayoutParams)c.getLayoutParams();
            lp.width=lp.height=d;
            lp.leftMargin=left+Math.round(c.button.cx(w,h)-d*.5f);
            lp.topMargin=top+Math.round(c.button.cy(w,h)-d*.5f);
            c.setLayoutParams(lp);
        }
    }

    private final class Control extends View {
        final VirtualPadLayout.Button button;
        final String action;
        String label,icon;
        final int token;
        Control(VirtualPadLayout.Button b){
            super(parent.getContext());
            button=b;token=generation;
            label=VirtualPadLayout.name((page==COMBO || page==SELECTOR)?VirtualPadLayout.COMBAT:page,b.action);
            icon=b.icon;
            action=VirtualPadLayout.key(b.action);
            setContentDescription(label);
            setClickable(true);
        }
        void setInteractionHint(int hint){
            label=VirtualPadLayout.interactionLabel(hint);
            icon=VirtualPadLayout.interactionIcon(hint,button.icon);
            setContentDescription(label);
            invalidate();
        }
        @Override protected void onDraw(Canvas canvas){
            float r=getWidth()*.5f;
            VirtualPadIcons.draw(canvas,r,r,r,icon,button.label?label:"",isPressed());
        }
        private final Runnable repeatDirection=new Runnable(){
            @Override public void run(){
                if(!isPressed() || !isShown() || token!=generation || !active)return;
                input.send(token,action,true);
                postDelayed(this,120);
            }
        };
        void release(){
            if(isPressed()){
                removeCallbacks(repeatDirection);
                setPressed(false);invalidate();
                input.send(token,action,false);
            }
        }
        @Override public boolean onTouchEvent(MotionEvent e){
            switch(e.getActionMasked()){
                case MotionEvent.ACTION_DOWN:
                    float r=getWidth()*.5f;
                    if(Math.hypot(e.getX()-r,e.getY()-r)>r)return false;
                    setPressed(true);invalidate();
                    input.send(token,action,true);
                    if(VirtualPadLayout.isDirection(action))postDelayed(repeatDirection,400);
                    break;
                case MotionEvent.ACTION_CANCEL:
                case MotionEvent.ACTION_UP:
                    release();break;
            }
            return true;
        }
        @Override public boolean performClick(){
            super.performClick();
            if(!isPressed() && isShown()){input.send(token,action,true);input.send(token,action,false);}
            return true;
        }
    }
}

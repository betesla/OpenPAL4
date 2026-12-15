package org.pal4.port;

import android.app.Activity;
import android.os.Bundle;
import android.os.SystemClock;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.widget.FrameLayout;

/** 在真实 Android 事件分派中验证透传、多点触控和取消，不启动游戏。 */
public final class GamepadInputProbe extends Activity {
    private float x,y;
    private float orbitX,orbitY;
    private int aDown,aUp,xDown,xUp,background;
    @Override public void onCreate(Bundle state){
        super.onCreate(state);FrameLayout root=new FrameLayout(this);
        View underlying=new View(this);underlying.setOnTouchListener((view,event)->{background++;return true;});root.addView(underlying);
        MovementControls controls=new MovementControls(this,(horizontal,forward)->{x=horizontal;y=forward;},pressed->{},(code,pressed)->{
            if(code==KeyEvent.KEYCODE_BUTTON_A){if(pressed)aDown++;else aUp++;}
            if(code==KeyEvent.KEYCODE_BUTTON_X){if(pressed)xDown++;else xUp++;}
        });
        controls.setCameraListener((horizontal,vertical)->{orbitX+=horizontal;orbitY+=vertical;});
        root.addView(controls,new FrameLayout.LayoutParams(-1,-1));setContentView(root);
        root.post(()->{try{
            float d=getResources().getDisplayMetrics().density,w=root.getWidth(),h=root.getHeight();
            float sx=92*d,sy=h-98*d,ax=w-52*d,ay=sy,xx=w-100*d,xy=sy-48*d;
            send(root,MotionEvent.ACTION_DOWN,new float[]{w*.1f,h/4});send(root,MotionEvent.ACTION_UP,new float[]{w*.1f,h/4});
            require(background==2,"控制区外触摸未透传");
            send(root,MotionEvent.ACTION_DOWN,new float[]{sx,sy});send(root,MotionEvent.ACTION_MOVE,new float[]{sx+54*d,sy});
            require(x>.99f && Math.abs(y)<.001f,"摇杆方向错误");
            send(root,MotionEvent.ACTION_POINTER_DOWN|(1<<MotionEvent.ACTION_POINTER_INDEX_SHIFT),new float[]{sx+54*d,sy,ax,ay});
            require(aDown==1 && x>.99f,"移动与 A 不能同时按下");
            send(root,MotionEvent.ACTION_MOVE,new float[]{sx+54*d,sy,ax,ay});require(aDown==1,"移动事件重复确认");
            send(root,MotionEvent.ACTION_POINTER_UP|(1<<MotionEvent.ACTION_POINTER_INDEX_SHIFT),new float[]{sx+54*d,sy,ax,ay});
            require(aUp==1 && x>.99f,"松 A 错误取消摇杆");
            send(root,MotionEvent.ACTION_CANCEL,new float[]{sx+54*d,sy});require(x==0 && y==0,"取消后摇杆未归零");
            if(BuildConfig.MODERN_GAMEPAD){
                send(root,MotionEvent.ACTION_DOWN,new float[]{sx,sy});send(root,MotionEvent.ACTION_MOVE,new float[]{sx+54*d,sy});
                send(root,MotionEvent.ACTION_POINTER_DOWN|(1<<MotionEvent.ACTION_POINTER_INDEX_SHIFT),new float[]{sx+54*d,sy,w*.6f,h*.35f});
                send(root,MotionEvent.ACTION_MOVE,new float[]{sx+54*d,sy,w*.6f+20,h*.35f+10});
                require(x>.99f && orbitX<0 && orbitY>0,"移动与右侧镜头拖动不能同时执行");
                send(root,MotionEvent.ACTION_CANCEL,new float[]{sx+54*d,sy,w*.6f+20,h*.35f+10});
                float previousOrbit=orbitX;
                controls.setModalVisible(true);
                send(root,MotionEvent.ACTION_DOWN,new float[]{w*.6f,h*.35f});send(root,MotionEvent.ACTION_MOVE,new float[]{w*.6f+20,h*.35f});send(root,MotionEvent.ACTION_UP,new float[]{w*.6f+20,h*.35f});
                require(orbitX==previousOrbit && x==0 && y==0,"模态对白允许镜头或移动输入");
                controls.setModalVisible(false);controls.setMovieVisible(true);xx=w-52*d;xy=46*d;
            }
            send(root,MotionEvent.ACTION_DOWN,new float[]{xx,xy});send(root,MotionEvent.ACTION_UP,new float[]{xx,xy});
            require(xDown==1 && xUp==1,"X 按钮事件错误");
            controls.setMovieVisible(false);
            controls.setVisibility(View.GONE);
            require(controls.key(KeyEvent.KEYCODE_W,true) && y>.99f,"隐藏叠加层后键盘前进失效");
            require(controls.key(KeyEvent.KEYCODE_W,false) && y==0,"隐藏叠加层后松键未归零");
            controls.setEnabled(false);
            require(!controls.key(KeyEvent.KEYCODE_W,true) && y==0,"菜单禁用输入后仍可移动");
            controls.setEnabled(true);controls.reset();controls.setVisibility(View.VISIBLE);
            android.util.Log.i("PAL4GamepadProbe","PASS passthrough/multitouch/one-confirm/release/cancel/X/hidden-keyboard/disabled-input modern="+BuildConfig.MODERN_GAMEPAD+" camera-modal-checks="+BuildConfig.MODERN_GAMEPAD);
        }catch(Throwable error){android.util.Log.e("PAL4GamepadProbe","FAIL",error);}finally{finish();}});
    }
    private static void require(boolean value,String error){if(!value)throw new IllegalStateException(error);}
    private static void send(View root,int action,float[] points){
        int count=points.length/2;MotionEvent.PointerProperties[] properties=new MotionEvent.PointerProperties[count];MotionEvent.PointerCoords[] coordinates=new MotionEvent.PointerCoords[count];
        for(int i=0;i<count;i++){properties[i]=new MotionEvent.PointerProperties();properties[i].id=i;properties[i].toolType=MotionEvent.TOOL_TYPE_FINGER;
            coordinates[i]=new MotionEvent.PointerCoords();coordinates[i].x=points[i*2];coordinates[i].y=points[i*2+1];coordinates[i].pressure=1;coordinates[i].size=1;}
        long now=SystemClock.uptimeMillis();MotionEvent event=MotionEvent.obtain(now,now,action,count,properties,coordinates,0,0,1,1,0,0,InputDevice.SOURCE_TOUCHSCREEN,0);
        try{root.dispatchTouchEvent(event);}finally{event.recycle();}
    }
}

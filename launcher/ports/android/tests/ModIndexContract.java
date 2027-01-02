package org.pal4.port;

import android.app.Instrumentation;
import android.content.Context;
import android.os.Bundle;
import android.util.Log;
import android.view.ContextThemeWrapper;
import android.view.View;
import android.view.ViewGroup;
import android.widget.EditText;
import android.widget.ListView;
import android.widget.Switch;
import android.widget.TextView;

import java.util.ArrayList;
import java.util.List;

/** Off-screen Android instrumentation. Only the in-memory adapter sees synthetic rows. */
public final class ModIndexContract extends Instrumentation {
    @Override public void onCreate(Bundle args) { super.onCreate(args); start(); }

    @Override public void onStart() {
        Bundle result = new Bundle();
        runOnMainSync(() -> {
            try {
                result.putInt("rows780", exercise(780,360,false));
                result.putInt("rows560", exercise(560,300,true));
                result.putString("index","PASS");
            } catch (Throwable e) { result.putString("error",Log.getStackTraceString(e)); }
        });
        finish(result.containsKey("error") ? 0 : -1,result);
    }

    private static void check(boolean condition, String message) {
        if (!condition) throw new AssertionError(message);
    }

    private static <T extends View> T find(View v, Class<T> type, String prefix) {
        if (type.isInstance(v) && (prefix == null ||
                ((TextView)v).getText().toString().startsWith(prefix))) return type.cast(v);
        if (v instanceof ViewGroup group) {
            for (int i=0; i<group.getChildCount(); ++i) {
                T found = find(group.getChildAt(i),type,prefix);
                if (found!=null) return found;
            }
        }
        return null;
    }

    private static void layout(View view,int width,int height) {
        view.measure(View.MeasureSpec.makeMeasureSpec(width,View.MeasureSpec.EXACTLY),
            View.MeasureSpec.makeMeasureSpec(height,View.MeasureSpec.EXACTLY));
        view.layout(0,0,width,height);
    }

    private int exercise(int width, int height, boolean light) {
        Context context = new ContextThemeWrapper(getTargetContext(),android.R.style.Theme_Material_NoActionBar);
        Runnable noop = () -> {};
        AndroidLauncherView host = new AndroidLauncherView(context, light ? 1 : 2,light,noop,noop,
                noop,noop,x -> {},noop,noop,noop,noop,noop,noop,noop);
        int w=host.dp(width), h=host.dp(height-49);
        layout(host,w,host.dp(height));
        int[] selected = {-1, -1};
        List<ModIndexView.Row> rows = new ArrayList<>();
        for (int i=0; i<96; i++) {
            int index=i;
            boolean enabled=(index%2==0);
            rows.add(new ModIndexView.Row("test.fixture."+i,"列表测试 · "+i, "1.0."+i, "测试来源",
                "1.0 MB", null, enabled ? ModIndexView.Status.ENABLED :
                ModIndexView.Status.DISABLED,enabled,() -> selected[0]=index,value -> selected[1]=index));
        }
        ModIndexView.Position pos = new ModIndexView.Position();
        ModIndexView page = new ModIndexView(host,rows,pos,false);
        View root=page.view();
        layout(root,w,h);
        ListView list=find(root,ListView.class,null);
        int visible=list.getChildCount();
        check(list.getCount()==96 && visible>=3 && visible<10,"full list should recycle rows");
        check(list.getChildAt(0).getHeight()>=host.dp(48),"touch target too small");
        check(find(root,TextView.class,"启用")!=null,"missing enable header");
        check(find(root,TextView.class,"上次启动")==null && find(root,TextView.class,"下次")==null,
                "launch timing does not belong in the list");
        list.setSelectionFromTop(67,0);
        layout(root,w,h);
        check(list.getFirstVisiblePosition()==67,"scroll");
        page.remember();
        check(pos.first==67 && selected[1]==-1,"rebind toggled a package");
        list.performItemClick(list.getChildAt(0),67,67);
        find(list.getChildAt(0),Switch.class,null).performClick();
        check(selected[0]==67 && selected[1]==67,"recycled actions");
        EditText input=find(root,EditText.class,null);
        input.setText("FIXTURE.92");
        layout(root,w,h);
        check(list.getCount()==1,"query by id");
        find(root,TextView.class,"已停用").performClick();
        layout(root,w,h);
        check(list.getCount()==0,"combined filter");
        input.setText("");
        layout(root,w,h);
        check(list.getCount()==48 && ((ModIndexView.Row)list.getItemAtPosition(0)).id.endsWith(".1"),"state filter");
        check(selected[1]==67,"filter fired toggle");
        return visible;
    }
}

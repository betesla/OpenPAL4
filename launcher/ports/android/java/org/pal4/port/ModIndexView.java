package org.pal4.port;

import android.content.res.ColorStateList;
import android.graphics.Bitmap;
import android.graphics.drawable.ColorDrawable;
import android.text.Editable;
import android.text.TextUtils;
import android.text.TextWatcher;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.*;

import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.function.Consumer;

import static android.view.ViewGroup.LayoutParams.*;

/** Filterable, recycling list. No package identifiers or trial actions belong here. */
final class ModIndexView extends ModControls {
    enum Status { ENABLED, DISABLED, BROKEN, AVAILABLE }
    static final class Row {
        final String id, name, version, source, size, key;
        final Bitmap image;
        final Status status;
        final boolean enabled;
        final Runnable details;
        final Consumer<Boolean> toggle;
        Row(String id, String name, String version, String source, String size,
            Bitmap image, Status status, boolean enabled, Runnable details, Consumer<Boolean> toggle) {
            this.id = id; this.name = name; this.version = version; this.source = source;
            this.size = size; this.image = image; this.status = status;
            this.enabled = enabled; this.details = details; this.toggle = toggle;
            key = (name + " " + id + " " + version + " " + source).toLowerCase(Locale.ROOT);
        }
    }

    static final class Position {
        String query = "";
        int filter, first, offset;
    }

    private final List<Row> all;
    private final List<Row> filtered = new ArrayList<>();
    private final Position position;
    private final boolean store;
    private final ListView results;
    private final LinearLayout container;
    private final List<TextView> filters = new ArrayList<>();
    private final TextView clear;
    private final Rows adapter = new Rows();

    ModIndexView(AndroidLauncherView launcher, List<Row> rows, Position memory, boolean store) {
        super(launcher);
        this.store = store;
        all = rows;
        position = memory;
        container = line(false);
        container.setFocusableInTouchMode(true);
        int pad = dp(compact ? 8 : 16);
        LinearLayout tools = line(true);
        tools.setPadding(pad,0,pad,0);
        EditText search = new EditText(context);
        search.setSingleLine();
        search.setHint(compact ? LauncherI18n.tr("android.index.search") : LauncherI18n.tr("android.index.hint"));
        search.setTextColor(ink);
        search.setHintTextColor(muted);
        search.setTextSize(14);
        search.setImeOptions(EditorInfo.IME_ACTION_SEARCH | EditorInfo.IME_FLAG_NO_EXTRACT_UI);
        search.setBackground(null);
        search.setPadding(dp(10),0,0,0);
        search.setText(memory.query);
        search.setSelection(memory.query.length());
        search.setOnEditorActionListener((v,id,event) -> {
            context.getSystemService(InputMethodManager.class).hideSoftInputFromWindow(v.getWindowToken(),0);
            container.requestFocus(); return true;
        });
        LinearLayout field = line(true);
        field.setBackground(surface(panel,edge,8));
        field.setGravity(Gravity.CENTER_VERTICAL);
        put(field,search,0,MATCH_PARENT,1,0);
        clear = command("×",false,() -> search.setText(""));
        clear.setContentDescription(LauncherI18n.tr("android.index.clear"));
        clear.setBackground(null);
        clear.setTextSize(19);
        clear.setPadding(0,0,0,0);
        put(field,clear,48,MATCH_PARENT,0,0);
        put(tools,field,0,42,1,0);
        HorizontalScrollView chips = new HorizontalScrollView(context);
        chips.setHorizontalScrollBarEnabled(false);
        LinearLayout buttons = line(true);
        chips.addView(buttons);
        int[] counts = new int[4];
        for (Row item : rows) {
            counts[0]++;
            if (store) counts[item.status == Status.AVAILABLE ? 2 : 1]++;
            else counts[item.status == Status.BROKEN ? 3 : item.enabled ? 1 : 2]++;
        }
        String[] labels = store ? new String[]{LauncherI18n.tr("android.index.all"),LauncherI18n.tr("android.mod.installed"),LauncherI18n.tr("android.index.available")} : new String[]{LauncherI18n.tr("android.index.all"),LauncherI18n.tr("android.mod.enabled"),LauncherI18n.tr("android.index.off"),LauncherI18n.tr("android.index.error")};
        if (memory.filter == 3 && counts[3] == 0) memory.filter = 0;
        for (int i=0;i<labels.length;i++) {
            if (i==3 && counts[3]==0) continue;
            int index=i;
            TextView chip = command(labels[i] + " " + counts[i],false,() -> {
                position.filter=index;
                update(true);
            });
            chip.setTextSize(14);
            chip.setPadding(dp(10),0,dp(10),0);
            filters.add(chip);
            fit(buttons,chip,2);
        }
        put(tools,chips,0,WRAP_CONTENT,compact ? 1.6f : 1.37f,8);
        chips.setFillViewport(true);
        tools.setMinimumHeight(dp(52));
        add(container,tools,0);
        LinearLayout headings = line(true);
        headings.setBackgroundColor(rail);
        headings.setPadding(pad,dp(4),pad,dp(4));
        share(headings,cell(LauncherI18n.tr("android.index.name"),12,muted,false),0);
        TextView action = cell(store ? LauncherI18n.tr("android.index.details") : LauncherI18n.tr("android.mod.enable"),12,muted,false);
        action.setGravity(store ? Gravity.CENTER : Gravity.END);
        columns(headings,cell(LauncherI18n.tr("android.mod.version"),12,muted,false),cell(LauncherI18n.tr("android.mod.source"),12,muted,false),
            cell(LauncherI18n.tr("android.index.size"),12,muted,false),store ? cell(LauncherI18n.tr("android.index.state"),12,muted,false) : null,action);
        add(container,headings,0);

        FrameLayout viewport = new FrameLayout(context);
        results = new ListView(context);
        results.setDivider(new ColorDrawable(edge));
        results.setDividerHeight(1);
        results.setFastScrollEnabled(true);
        results.setAdapter(adapter);
        results.setOnItemClickListener((parent,view,index,id) -> filtered.get(index).details.run());
        viewport.addView(results);
        TextView empty = text(LauncherI18n.tr("android.index.empty"),14,muted,false);
        empty.setGravity(Gravity.CENTER);
        viewport.addView(empty);
        results.setEmptyView(empty);
        put(container,viewport,MATCH_PARENT,0,1,0);
        search.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s,int start,int count,int after) { }
            @Override public void onTextChanged(CharSequence s,int start,int before,int count) { }
            @Override public void afterTextChanged(Editable s) { position.query=s.toString(); update(true); }
        });
        update(false);
    }

    View view() { return container; }

    void remember() {
        if (results.getChildCount()==0) return;
        position.first=results.getFirstVisiblePosition();
        position.offset=results.getChildAt(0).getTop();
    }

    private void update(boolean reset) {
        if (reset) { position.first=0; position.offset=0; }
        String query=position.query.trim().toLowerCase(Locale.ROOT);
        clear.setVisibility(position.query.isEmpty() ? View.GONE : View.VISIBLE);
        filtered.clear();
        for (Row item : all) {
            int index = store ? (item.status == Status.AVAILABLE ? 2 : 1)
                : item.status == Status.BROKEN ? 3 : item.enabled ? 1 : 2;
            if ((position.filter==0 || index==position.filter) && item.key.contains(query)) filtered.add(item);
        }
        for (int i=0;i<filters.size();i++) {
            TextView button=filters.get(i);
            boolean selected=position.filter==i;
            button.setSelected(selected);
            button.setTextColor(selected ? gold : muted);
            button.setBackground(surface(selected ? accentPanel : bg,0,8));
        }
        adapter.notifyDataSetChanged();
        results.setSelectionFromTop(Math.min(position.first,Math.max(0,filtered.size()-1)),position.offset);
    }

    private TextView cell(String title, int sp, int color, boolean bold) {
        TextView value=text(title,sp,color,bold);
        value.setSingleLine();
        value.setEllipsize(TextUtils.TruncateAt.END);
        return value;
    }

    private void columns(LinearLayout row,View version,View from,View bytes,View installation,View control) {
        put(row,version,compact ? 69 : 78,WRAP_CONTENT,0,4);
        if (!compact) {
            put(row,from,108,WRAP_CONTENT,0,4);
            put(row,bytes,86,WRAP_CONTENT,0,4);
        }
        if (store) put(row,installation,compact ? 91 : 100,WRAP_CONTENT,0,4);
        put(row,control,store ? 52 : 76,WRAP_CONTENT,0,4);
    }

    private final class Holder {
        final LinearLayout row=line(true), names=line(false);
        final FrameLayout icon=new FrameLayout(context);
        final TextView name=cell("",15,ink,true), id=cell("",12,muted,false);
        final TextView version=cell("",14,ink,false), source=cell("",13,muted,false);
        final TextView size=cell("",13,muted,false), installation=store ? cell("",13,muted,false) : null;
        final Switch toggle=new Switch(context);
        final TextView arrow=cell("›",22,muted,false);
        Bitmap thumbnail;
        Holder() {
            int pad=dp(compact ? 8 : 16);
            row.setPadding(pad,0,pad,0);
            row.setMinimumHeight(dp(48));
            put(row,icon,34,34,0,0);
            add(names,name,0);
            add(names,id,1);
            share(row,names,8);
            toggle.setMinHeight(dp(48));
            toggle.setGravity(Gravity.CENTER_VERTICAL);
            toggle.setFocusable(false);
            arrow.setGravity(Gravity.CENTER);
            columns(row,version,source,size,installation,store ? arrow : toggle);
            row.setTag(this);
        }
        void bind(Row data, int index) {
            row.setBackgroundColor(index%2==0 ? panel : bg);
            boolean broken=data.status==Status.BROKEN;
            name.setText(broken && !store ? LauncherI18n.trf("android.index.broken_name", data.name) : data.name);
            name.setTextColor(broken ? danger : ink);
            id.setText(data.id);
            version.setText(data.version); source.setText(data.source); size.setText(data.size);
            if (store) {
                installation.setText(broken ? LauncherI18n.tr("android.index.broken") : data.status==Status.AVAILABLE ? LauncherI18n.tr("android.index.available") : LauncherI18n.tr("android.mod.installed"));
                installation.setTextColor(broken ? danger : muted);
            }
            if (thumbnail!=data.image || data.image==null) {
                thumbnail=data.image;
                icon.removeAllViews();
                if (thumbnail!=null) icon.addView(picture(thumbnail,null,null));
                else {
                    TextView letter=text(data.name.isEmpty() ? "M" : data.name.substring(0,1),16,gold,true);
                    letter.setGravity(Gravity.CENTER);
                    letter.setBackground(surface(accentPanel,0,7));
                    icon.addView(letter);
                }
            }
            if (!store) {
                toggle.setOnCheckedChangeListener(null);
                toggle.setChecked(data.enabled);
                toggle.setEnabled(data.toggle!=null && (data.enabled || data.status!=Status.BROKEN));
                toggle.setContentDescription(LauncherI18n.trf("android.index.toggle", data.name));
                toggle.setThumbTintList(ColorStateList.valueOf(data.enabled ? good : muted));
                toggle.setTrackTintList(ColorStateList.valueOf(data.enabled ? (good & 0xffffff)|0x66000000 : edge));
                toggle.setOnCheckedChangeListener((button,checked) -> {
                    if (checked!=data.enabled && data.toggle!=null) data.toggle.accept(checked);
                });
            }
        }
    }

    private final class Rows extends BaseAdapter {
        public int getCount(){ return filtered.size(); }
        public Row getItem(int index){ return filtered.get(index); }
        public long getItemId(int index){ return index; }
        public View getView(int index,View recycled,ViewGroup parent) {
            Holder holder = recycled==null ? new Holder() : (Holder)recycled.getTag();
            holder.bind(getItem(index),index);
            return holder.row;
        }
    }
}

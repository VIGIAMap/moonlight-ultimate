package com.limelight.grid;

import android.content.Context;
import android.view.View;
import android.widget.ImageView;
import android.widget.ProgressBar;
import android.widget.TextView;

import com.limelight.PcView;
import com.limelight.R;
import com.limelight.nvstream.http.ComputerDetails;
import com.limelight.nvstream.http.PairingManager;
import com.limelight.preferences.PreferenceConfiguration;
import com.limelight.utils.LuarTheme;

import java.util.Collections;
import java.util.Comparator;

public class PcGridAdapter extends GenericGridAdapter<PcView.ComputerObject> {
    public interface WakeOnLanListener {
        void onWakeOnLan(ComputerDetails computer);
    }

    private WakeOnLanListener wakeOnLanListener;

    public PcGridAdapter(Context context, PreferenceConfiguration prefs) {
        super(context, getLayoutIdForPreferences(prefs));
    }

    public void setWakeOnLanListener(WakeOnLanListener listener) {
        this.wakeOnLanListener = listener;
    }

    private static int getLayoutIdForPreferences(PreferenceConfiguration prefs) {
        return R.layout.pc_grid_item;
    }

    public void updateLayoutWithPreferences(Context context, PreferenceConfiguration prefs) {
        // This will trigger the view to reload with the new layout
        setLayoutId(getLayoutIdForPreferences(prefs));
    }

    public void addComputer(PcView.ComputerObject computer) {
        itemList.add(computer);
        sortList();
    }

    private void sortList() {
        Collections.sort(itemList, new Comparator<PcView.ComputerObject>() {
            @Override
            public int compare(PcView.ComputerObject lhs, PcView.ComputerObject rhs) {
                return lhs.details.name.toLowerCase().compareTo(rhs.details.name.toLowerCase());
            }
        });
    }

    public boolean removeComputer(PcView.ComputerObject computer) {
        return itemList.remove(computer);
    }

    @Override
    public void populateView(View parentView, ImageView imgView, ProgressBar prgView, TextView txtView, ImageView overlayView, PcView.ComputerObject obj) {
        LuarTheme.Palette p = LuarTheme.current(parentView.getContext());
        float d = parentView.getResources().getDisplayMetrics().density;
        parentView.setBackground(LuarTheme.createFocusableCard(
                p, 14f * d, Math.max(1, Math.round(d)), Math.max(2, Math.round(2.5f * d))));

        imgView.setImageResource(R.drawable.ic_computer);
        if (obj.details.state == ComputerDetails.State.ONLINE) {
            imgView.setAlpha(1.0f);
        }
        else {
            imgView.setAlpha(0.45f);
        }

        if (obj.details.state == ComputerDetails.State.UNKNOWN) {
            prgView.setVisibility(View.VISIBLE);
        }
        else {
            prgView.setVisibility(View.INVISIBLE);
        }

        txtView.setText(obj.details.name);
        txtView.setTextColor(obj.details.state == ComputerDetails.State.ONLINE ? p.fg : p.fgMuted);
        txtView.setAlpha(obj.details.state == ComputerDetails.State.ONLINE ? 1.0f : 0.72f);

        // Vodka / Luar Sunset compact status pill (mirrors Desktop PcView.qml)
        TextView subTextView = parentView.findViewById(R.id.grid_subtext);
        if (subTextView != null) {
            int statusTextRes;
            int statusColor;
            int pillFill;
            int pillStroke;
            if (obj.details.state == ComputerDetails.State.ONLINE) {
                if (obj.details.pairState == PairingManager.PairState.PAIRED) {
                    statusTextRes = R.string.ultimate_status_online;
                    statusColor = p.ok;
                    pillFill = 0x244ADE80;
                    pillStroke = 0x554ADE80;
                }
                else {
                    statusTextRes = R.string.ultimate_status_pairing;
                    statusColor = p.accentFg;
                    pillFill = p.accent;
                    pillStroke = p.accent;
                }
            }
            else if (obj.details.state == ComputerDetails.State.OFFLINE) {
                statusTextRes = R.string.ultimate_status_offline;
                statusColor = p.fgSubtle;
                pillFill = p.surface;
                pillStroke = p.border;
            }
            else {
                statusTextRes = R.string.ultimate_status_checking;
                statusColor = p.fgSubtle;
                pillFill = p.surface;
                pillStroke = p.border;
            }
            subTextView.setText(statusTextRes);
            subTextView.setTextColor(statusColor);
            subTextView.setTypeface(null, android.graphics.Typeface.BOLD);
            subTextView.setPadding(Math.round(8 * d), Math.round(2 * d), Math.round(8 * d), Math.round(2 * d));
            subTextView.setBackground(LuarTheme.createFocusablePill(
                    pillFill, pillStroke, p.accent, 12f * d, Math.max(1, Math.round(d)), Math.max(1, Math.round(d))));
            subTextView.setAlpha(1.0f);
        }

        if (obj.details.state == ComputerDetails.State.OFFLINE) {
            overlayView.setImageResource(R.drawable.ic_pc_offline);
            overlayView.setAlpha(0.4f);
            overlayView.setVisibility(View.VISIBLE);
        }
        // We must check if the status is exactly online and unpaired
        // to avoid colliding with the loading spinner when status is unknown
        else if (obj.details.state == ComputerDetails.State.ONLINE &&
                obj.details.pairState == PairingManager.PairState.NOT_PAIRED) {
            overlayView.setImageResource(R.drawable.ic_lock);
            overlayView.setAlpha(1.0f);
            overlayView.setVisibility(View.VISIBLE);
        }
        else {
            overlayView.setVisibility(View.GONE);
        }

        TextView wolButton = parentView.findViewById(R.id.grid_wol_button);
        if (wolButton != null) {
            if (obj.details.state == ComputerDetails.State.OFFLINE
                    && obj.details.macAddress != null
                    && !obj.details.macAddress.isEmpty()
                    && wakeOnLanListener != null) {
                final ComputerDetails target = obj.details;
                wolButton.setVisibility(View.VISIBLE);
                wolButton.setOnClickListener(new View.OnClickListener() {
                    @Override
                    public void onClick(View v) {
                        wakeOnLanListener.onWakeOnLan(target);
                    }
                });
            }
            else {
                wolButton.setVisibility(View.GONE);
                wolButton.setOnClickListener(null);
            }
        }
    }
}

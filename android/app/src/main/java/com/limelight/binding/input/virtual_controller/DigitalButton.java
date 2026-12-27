/**
 * Created by Karim Mreisi.
 */

package com.limelight.binding.input.virtual_controller;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RectF;
import android.graphics.drawable.Drawable;
import android.view.MotionEvent;

import java.util.ArrayList;
import java.util.List;

/**
 * This is a digital button on screen element. It is used to get click and double click user input.
 */
public class DigitalButton extends VirtualControllerElement {

    /**
     * Listener interface to update registered observers.
     */
    public interface DigitalButtonListener {

        /**
         * onClick event will be fired on button click.
         */
        void onClick();

        /**
         * onLongClick event will be fired on button long click.
         */
        void onLongClick();

        /**
         * onRelease event will be fired on button unpress.
         */
        void onRelease();
    }

    private List<DigitalButtonListener> listeners = new ArrayList<>();
    private String text = "";
    private int icon = -1;
    private long timerLongClickTimeout = 3000;
    private final Runnable longClickRunnable = new Runnable() {
        @Override
        public void run() {
            onLongClickCallback();
        }
    };

    private final Paint paint = new Paint();
    private final RectF rect = new RectF();

    private int layer;
    private DigitalButton movingButton = null;

    boolean inRange(float x, float y) {
        return (this.getX() < x && this.getX() + this.getWidth() > x) &&
                (this.getY() < y && this.getY() + this.getHeight() > y);
    }

    public boolean checkMovement(float x, float y, DigitalButton movingButton) {
        // check if the movement happened in the same layer
        if (movingButton.layer != this.layer) {
            return false;
        }

        // save current pressed state
        boolean wasPressed = isPressed();

        // check if the movement directly happened on the button
        if ((this.movingButton == null || movingButton == this.movingButton)
                && this.inRange(x, y)) {
            // set button pressed state depending on moving button pressed state
            if (this.isPressed() != movingButton.isPressed()) {
                this.setPressed(movingButton.isPressed());
            }
        }
        // check if the movement is outside of the range and the movement button
        // is the saved moving button
        else if (movingButton == this.movingButton) {
            this.setPressed(false);
        }

        // check if a change occurred
        if (wasPressed != isPressed()) {
            if (isPressed()) {
                // is pressed set moving button and emit click event
                this.movingButton = movingButton;
                onClickCallback();
            } else {
                // no longer pressed reset moving button and emit release event
                this.movingButton = null;
                onReleaseCallback();
            }

            invalidate();

            return true;
        }

        return false;
    }

    private void checkMovementForAllButtons(float x, float y) {
        for (VirtualControllerElement element : virtualController.getElements()) {
            if (element != this && element instanceof DigitalButton) {
                ((DigitalButton) element).checkMovement(x, y, this);
            }
        }
    }

    public DigitalButton(VirtualController controller, int elementId, int layer, Context context) {
        super(controller, context, elementId);
        this.layer = layer;
    }

    public void addDigitalButtonListener(DigitalButtonListener listener) {
        listeners.add(listener);
    }

    public void setText(String text) {
        this.text = text;
        invalidate();
    }

    public void setIcon(int id) {
        this.icon = id;
        invalidate();
    }

    private boolean isShoulderOrTrigger() {
        return elementId == EID_LB || elementId == EID_RB ||
                elementId == EID_LT || elementId == EID_RT;
    }

    private boolean isFaceButton() {
        return elementId == EID_A || elementId == EID_B ||
                elementId == EID_X || elementId == EID_Y;
    }

    private int getButtonAccentColor() {
        switch (elementId) {
            case EID_A: return Color.rgb(75, 224, 137);   // A — green
            case EID_B: return Color.rgb(255, 101, 119);  // B — coral red
            case EID_X: return Color.rgb(81, 170, 255);   // X — blue
            case EID_Y: return Color.rgb(255, 207, 77);   // Y — amber
            default: return Color.rgb(53, 214, 232);      // Ultimate cyan
        }
    }

    @Override
    protected void onElementDraw(Canvas canvas) {
        canvas.drawColor(Color.TRANSPARENT);
        paint.setAntiAlias(true);
        paint.setTextAlign(Paint.Align.CENTER);

        float stroke = Math.max(1, getDefaultStrokeWidth());
        float glowPad = stroke * 1.1f;
        int opacity = Color.alpha(getDefaultColor());
        float opacityScale = opacity / 168f;
        boolean editing = virtualController.getControllerMode() != VirtualController.ControllerMode.Active;
        int accent = getButtonAccentColor();
        int rimColor = editing
                ? getDefaultColor()
                : (isFaceButton()
                    ? withAlpha(accent, Math.round((isPressed() ? 240f : 210f) * opacityScale))
                    : (isPressed() ? pressedColor : getDefaultColor()));

        rect.set(stroke + glowPad, stroke + glowPad,
                getWidth() - stroke - glowPad, getHeight() - stroke - glowPad);

        boolean pill = isShoulderOrTrigger();
        float corner = Math.min(rect.width(), rect.height()) * 0.42f;

        // Soft outer neon halo (no blur/RenderEffect — fast single Canvas stroke).
        if (!editing) {
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(stroke * (isPressed() ? 3.2f : 2.2f));
            paint.setColor(withAlpha(accent, Math.round((isPressed() ? 86f : 38f) * opacityScale)));
            if (pill) {
                canvas.drawRoundRect(rect, corner, corner, paint);
            } else {
                canvas.drawOval(rect, paint);
            }
        }

        // Translucent dark navy glass base with subtle accent tint.
        paint.setStyle(Paint.Style.FILL);
        if (pill) {
            paint.setColor(isPressed()
                    ? withAlpha(accent, Math.round(115f * opacityScale))
                    : Color.argb(clampAlpha(92f * opacityScale), 13, 23, 33));
            canvas.drawRoundRect(rect, corner, corner, paint);
        } else {
            paint.setColor(isPressed()
                    ? withAlpha(accent, Math.round(122f * opacityScale))
                    : withAlpha(accent, Math.round(48f * opacityScale)));
            canvas.drawOval(rect, paint);
            // Dark navy inner veil keeps labels crisp over bright scenes.
            paint.setColor(Color.argb(clampAlpha((isPressed() ? 42f : 78f) * opacityScale), 11, 18, 30));
            canvas.drawOval(rect, paint);
        }

        // Bottom neon reflection line on shoulder/trigger pills.
        if (pill && !editing) {
            float inset = Math.min(rect.width(), rect.height()) * 0.28f;
            float lineY = rect.bottom - stroke * 0.8f;
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeCap(Paint.Cap.ROUND);
            paint.setStrokeWidth(stroke * 0.9f);
            paint.setColor(withAlpha(accent, Math.round((isPressed() ? 220f : 120f) * opacityScale)));
            canvas.drawLine(rect.left + inset, lineY, rect.right - inset, lineY, paint);
        }

        // Crisp colored border ring (ABXY now keep their own color at rest).
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(isPressed() ? stroke * 1.45f : stroke);
        paint.setColor(rimColor);
        if (pill) {
            canvas.drawRoundRect(rect, corner, corner, paint);
        } else {
            canvas.drawOval(rect, paint);
        }

        if (icon != -1) {
            Drawable d = getResources().getDrawable(icon);
            d.setBounds(5, 5, getWidth() - 5, getHeight() - 5);
            d.draw(canvas);
        }
        else {
            paint.setStyle(Paint.Style.FILL);
            // Keep ABXY colors even at rest; respect opacity slider.
            paint.setColor(isFaceButton()
                    ? withAlpha(accent, Math.round(240f * opacityScale))
                    : Color.argb(clampAlpha(235f * opacityScale), 234, 242, 248));
            float textSize = pill
                    ? Math.min(getPercent(getWidth(), 28), getPercent(getHeight(), 42))
                    : getPercent(Math.min(getWidth(), getHeight()), 36);
            paint.setTextSize(textSize);
            Paint.FontMetrics fm = paint.getFontMetrics();
            float textY = rect.centerY() - (fm.ascent + fm.descent) / 2f;
            canvas.drawText(text, rect.centerX(), textY, paint);
        }
    }

    private int clampAlpha(float alpha) {
        return Math.max(0, Math.min(255, Math.round(alpha)));
    }

    private int withAlpha(int color, int alpha) {
        return (Math.max(0, Math.min(255, alpha)) << 24) | (color & 0x00FFFFFF);
    }

    private void onClickCallback() {
        _DBG("clicked");
        // notify listeners
        for (DigitalButtonListener listener : listeners) {
            listener.onClick();
        }

        virtualController.getHandler().removeCallbacks(longClickRunnable);
        virtualController.getHandler().postDelayed(longClickRunnable, timerLongClickTimeout);
    }

    private void onLongClickCallback() {
        _DBG("long click");
        // notify listeners
        for (DigitalButtonListener listener : listeners) {
            listener.onLongClick();
        }
    }

    private void onReleaseCallback() {
        _DBG("released");
        // notify listeners
        for (DigitalButtonListener listener : listeners) {
            listener.onRelease();
        }

        // We may be called for a release without a prior click
        virtualController.getHandler().removeCallbacks(longClickRunnable);
    }

    @Override
    public boolean onElementTouchEvent(MotionEvent event) {
        // get masked (not specific to a pointer) action
        float x = getX() + event.getX();
        float y = getY() + event.getY();
        int action = event.getActionMasked();

        switch (action) {
            case MotionEvent.ACTION_DOWN: {
                movingButton = null;
                setPressed(true);
                onClickCallback();

                invalidate();

                return true;
            }
            case MotionEvent.ACTION_MOVE: {
                checkMovementForAllButtons(x, y);

                return true;
            }
            case MotionEvent.ACTION_CANCEL:
            case MotionEvent.ACTION_UP: {
                setPressed(false);
                onReleaseCallback();

                checkMovementForAllButtons(x, y);

                invalidate();

                return true;
            }
            default: {
            }
        }
        return true;
    }
}

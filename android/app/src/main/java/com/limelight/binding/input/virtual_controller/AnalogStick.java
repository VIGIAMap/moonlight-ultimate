/**
 * Created by Karim Mreisi.
 */

package com.limelight.binding.input.virtual_controller;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.RadialGradient;
import android.graphics.Shader;
import android.view.MotionEvent;

import java.util.ArrayList;
import java.util.List;

/**
 * This is a analog stick on screen element. It is used to get 2-Axis user input.
 */
public class AnalogStick extends VirtualControllerElement {

    /**
     * outer radius size in percent of the ui element
     */
    public static final int SIZE_RADIUS_COMPLETE = 90;
    /**
     * analog stick size in percent of the ui element
     */
    public static final int SIZE_RADIUS_ANALOG_STICK = 90;
    /**
     * dead zone size in percent of the ui element
     */
    public static final int SIZE_RADIUS_DEADZONE = 90;
    /**
     * time frame for a double click
     */
    public final static long timeoutDoubleClick = 350;

    /**
     * touch down time until the deadzone is lifted to allow precise movements with the analog sticks
     */
    public final static long timeoutDeadzone = 150;

    /**
     * Listener interface to update registered observers.
     */
    public interface AnalogStickListener {

        /**
         * onMovement event will be fired on real analog stick movement (outside of the deadzone).
         *
         * @param x horizontal position, value from -1.0 ... 0 .. 1.0
         * @param y vertical position, value from -1.0 ... 0 .. 1.0
         */
        void onMovement(float x, float y);

        /**
         * onClick event will be fired on click on the analog stick
         */
        void onClick();

        /**
         * onDoubleClick event will be fired on a double click in a short time frame on the analog
         * stick.
         */
        void onDoubleClick();

        /**
         * onRevoke event will be fired on unpress of the analog stick.
         */
        void onRevoke();
    }

    /**
     * Movement states of the analog sick.
     */
    private enum STICK_STATE {
        NO_MOVEMENT,
        MOVED_IN_DEAD_ZONE,
        MOVED_ACTIVE
    }

    /**
     * Click type states.
     */
    private enum CLICK_STATE {
        SINGLE,
        DOUBLE
    }

    /**
     * configuration if the analog stick should be displayed as circle or square
     */
    private boolean circle_stick = true; // TODO: implement square sick for simulations

    /**
     * outer radius, this size will be automatically updated on resize
     */
    private float radius_complete = 0;
    /**
     * analog stick radius, this size will be automatically updated on resize
     */
    private float radius_analog_stick = 0;
    /**
     * dead zone radius, this size will be automatically updated on resize
     */
    private float radius_dead_zone = 0;

    /**
     * horizontal position in relation to the center of the element
     */
    private float relative_x = 0;
    /**
     * vertical position in relation to the center of the element
     */
    private float relative_y = 0;


    private double movement_radius = 0;
    private double movement_angle = 0;

    private float position_stick_x = 0;
    private float position_stick_y = 0;

    private final Paint paint = new Paint();
    private RadialGradient baseGlowShader = null;
    private int cachedGlowOpacity = -1;
    private float cachedGlowRadius = -1f;

    private STICK_STATE stick_state = STICK_STATE.NO_MOVEMENT;
    private CLICK_STATE click_state = CLICK_STATE.SINGLE;

    private List<AnalogStickListener> listeners = new ArrayList<>();
    private long timeLastClick = 0;

    private static double getMovementRadius(float x, float y) {
        return Math.sqrt(x * x + y * y);
    }

    private static double getAngle(float way_x, float way_y) {
        // prevent divisions by zero for corner cases
        if (way_x == 0) {
            return way_y < 0 ? Math.PI : 0;
        } else if (way_y == 0) {
            if (way_x > 0) {
                return Math.PI * 3 / 2;
            } else if (way_x < 0) {
                return Math.PI * 1 / 2;
            }
        }
        // return correct calculated angle for each quadrant
        if (way_x > 0) {
            if (way_y < 0) {
                // first quadrant
                return 3 * Math.PI / 2 + Math.atan((double) (-way_y / way_x));
            } else {
                // second quadrant
                return Math.PI + Math.atan((double) (way_x / way_y));
            }
        } else {
            if (way_y > 0) {
                // third quadrant
                return Math.PI / 2 + Math.atan((double) (way_y / -way_x));
            } else {
                // fourth quadrant
                return 0 + Math.atan((double) (-way_x / -way_y));
            }
        }
    }

    public AnalogStick(VirtualController controller, Context context, int elementId) {
        super(controller, context, elementId);
        // reset stick position
        position_stick_x = getWidth() / 2;
        position_stick_y = getHeight() / 2;
    }

    public void addAnalogStickListener(AnalogStickListener listener) {
        listeners.add(listener);
    }

    private void notifyOnMovement(float x, float y) {
        _DBG("movement x: " + x + " movement y: " + y);
        // notify listeners
        for (AnalogStickListener listener : listeners) {
            listener.onMovement(x, y);
        }
    }

    private void notifyOnClick() {
        _DBG("click");
        // notify listeners
        for (AnalogStickListener listener : listeners) {
            listener.onClick();
        }
    }

    private void notifyOnDoubleClick() {
        _DBG("double click");
        // notify listeners
        for (AnalogStickListener listener : listeners) {
            listener.onDoubleClick();
        }
    }

    private void notifyOnRevoke() {
        _DBG("revoke");
        // notify listeners
        for (AnalogStickListener listener : listeners) {
            listener.onRevoke();
        }
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldw, int oldh) {
        // calculate new radius sizes depending
        radius_complete = getPercent(getCorrectWidth() / 2, 100) - 2 * getDefaultStrokeWidth();
        radius_dead_zone = getPercent(getCorrectWidth() / 2, 30);
        radius_analog_stick = getPercent(getCorrectWidth() / 2, 20);
        baseGlowShader = null;

        super.onSizeChanged(w, h, oldw, oldh);
    }

    @Override
    protected void onElementDraw(Canvas canvas) {
        canvas.drawColor(Color.TRANSPARENT);
        paint.setAntiAlias(true);
        float cx = getWidth() / 2f;
        float cy = getHeight() / 2f;
        float stroke = Math.max(1, getDefaultStrokeWidth());
        int opacity = Color.alpha(getDefaultColor());
        float opacityScale = opacity / 168f;
        boolean editing = virtualController.getControllerMode() != VirtualController.ControllerMode.Active;

        // Cached radial glow gives the translucent neon well without per-frame allocation.
        if (radius_complete > 0 && (baseGlowShader == null ||
                cachedGlowOpacity != opacity || Math.abs(cachedGlowRadius - radius_complete) > 0.5f)) {
            cachedGlowOpacity = opacity;
            cachedGlowRadius = radius_complete;
            baseGlowShader = new RadialGradient(
                    cx, cy, radius_complete,
                    new int[] {
                            Color.argb(Math.max(0, Math.min(255, Math.round(78f * opacityScale))), 24, 118, 152),
                            Color.argb(Math.max(0, Math.min(255, Math.round(62f * opacityScale))), 13, 23, 33),
                            Color.argb(Math.max(0, Math.min(255, Math.round(32f * opacityScale))), 53, 214, 232)
                    },
                    new float[] { 0f, 0.72f, 1f },
                    Shader.TileMode.CLAMP);
        }

        // Outer neon halo stroke (no blur overhead).
        if (!editing) {
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(stroke * (isPressed() ? 3.2f : 2.1f));
            paint.setColor(Color.argb(Math.max(0, Math.min(255,
                    Math.round((isPressed() ? 86f : 38f) * opacityScale))), 53, 214, 232));
            canvas.drawCircle(cx, cy, radius_complete, paint);
        }

        // Translucent navy base with cached cyan glow.
        paint.setStyle(Paint.Style.FILL);
        if (baseGlowShader != null && !editing) {
            paint.setShader(baseGlowShader);
            canvas.drawCircle(cx, cy, radius_complete, paint);
            paint.setShader(null);
        } else {
            paint.setColor(Color.argb(Math.round(66f * opacityScale), 13, 23, 33));
            canvas.drawCircle(cx, cy, radius_complete, paint);
        }

        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(isPressed() ? stroke * 1.35f : stroke);
        paint.setColor(isPressed() ? pressedColor : getDefaultColor());
        canvas.drawCircle(cx, cy, radius_complete, paint);

        // Directional micro-chevrons and diagonal ticks on the left stick ring.
        if (elementId == EID_LS && !editing) {
            drawLeftStickGuides(canvas, cx, cy, stroke, opacityScale);
        }

        paint.setStrokeWidth(Math.max(1, stroke * 0.75f));
        paint.setColor(Color.argb(Math.max(0, Math.min(255, Math.round(115f * opacityScale))), 145, 168, 184));
        canvas.drawCircle(cx, cy, radius_dead_zone, paint);

        float knobX = stick_state == STICK_STATE.NO_MOVEMENT ? cx : position_stick_x;
        float knobY = stick_state == STICK_STATE.NO_MOVEMENT ? cy : position_stick_y;
        float knobRadius = radius_analog_stick;
        if (!editing) {
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(stroke * (stick_state == STICK_STATE.NO_MOVEMENT ? 1.8f : 2.8f));
            paint.setColor(Color.argb(Math.max(0, Math.min(255,
                    Math.round((stick_state == STICK_STATE.NO_MOVEMENT ? 42f : 96f) * opacityScale))),
                    53, 214, 232));
            canvas.drawCircle(knobX, knobY, knobRadius, paint);
        }
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(stick_state == STICK_STATE.NO_MOVEMENT
                ? Color.argb(Math.round(122f * opacityScale), 18, 36, 54)
                : Color.argb(Math.round(160f * opacityScale), 20, 108, 134));
        canvas.drawCircle(knobX, knobY, knobRadius, paint);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(stroke);
        paint.setColor(stick_state == STICK_STATE.NO_MOVEMENT
                ? Color.argb(Math.max(0, Math.min(255, Math.round(195f * opacityScale))), 145, 168, 184)
                : pressedColor);
        canvas.drawCircle(knobX, knobY, knobRadius, paint);
    }

    private void drawLeftStickGuides(Canvas canvas, float cx, float cy, float stroke, float opacityScale) {
        int guideAlpha = Math.max(0, Math.min(255, Math.round(150f * opacityScale)));
        float guideRadius = radius_complete * 0.80f;
        float chevronHalf = Math.max(3f, radius_complete * 0.055f);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(Math.max(1f, stroke * 0.65f));
        paint.setStrokeCap(Paint.Cap.ROUND);
        paint.setStrokeJoin(Paint.Join.ROUND);
        paint.setColor(Color.argb(guideAlpha, 210, 232, 245));

        // Up, Down, Left, Right micro-chevrons.
        canvas.drawLine(cx - chevronHalf, cy - guideRadius + chevronHalf * 0.7f, cx, cy - guideRadius - chevronHalf * 0.4f, paint);
        canvas.drawLine(cx, cy - guideRadius - chevronHalf * 0.4f, cx + chevronHalf, cy - guideRadius + chevronHalf * 0.7f, paint);

        canvas.drawLine(cx - chevronHalf, cy + guideRadius - chevronHalf * 0.7f, cx, cy + guideRadius + chevronHalf * 0.4f, paint);
        canvas.drawLine(cx, cy + guideRadius + chevronHalf * 0.4f, cx + chevronHalf, cy + guideRadius - chevronHalf * 0.7f, paint);

        canvas.drawLine(cx - guideRadius + chevronHalf * 0.7f, cy - chevronHalf, cx - guideRadius - chevronHalf * 0.4f, cy, paint);
        canvas.drawLine(cx - guideRadius - chevronHalf * 0.4f, cy, cx - guideRadius + chevronHalf * 0.7f, cy + chevronHalf, paint);

        canvas.drawLine(cx + guideRadius - chevronHalf * 0.7f, cy - chevronHalf, cx + guideRadius + chevronHalf * 0.4f, cy, paint);
        canvas.drawLine(cx + guideRadius + chevronHalf * 0.4f, cy, cx + guideRadius - chevronHalf * 0.7f, cy + chevronHalf, paint);

        // Diagonal tick marks at 45° intervals.
        float tickInner = radius_complete * 0.76f;
        float tickOuter = radius_complete * 0.85f;
        float diag = 0.70710678f;
        paint.setColor(Color.argb(Math.max(0, Math.min(255, Math.round(110f * opacityScale))), 145, 168, 184));
        canvas.drawLine(cx + diag * tickInner, cy - diag * tickInner, cx + diag * tickOuter, cy - diag * tickOuter, paint);
        canvas.drawLine(cx - diag * tickInner, cy - diag * tickInner, cx - diag * tickOuter, cy - diag * tickOuter, paint);
        canvas.drawLine(cx + diag * tickInner, cy + diag * tickInner, cx + diag * tickOuter, cy + diag * tickOuter, paint);
        canvas.drawLine(cx - diag * tickInner, cy + diag * tickInner, cx - diag * tickOuter, cy + diag * tickOuter, paint);
    }

    private void updatePosition(long eventTime) {
        // get 100% way
        float complete = radius_complete - radius_analog_stick;

        // calculate relative way
        float correlated_y = (float) (Math.sin(Math.PI / 2 - movement_angle) * (movement_radius));
        float correlated_x = (float) (Math.cos(Math.PI / 2 - movement_angle) * (movement_radius));

        // update positions
        position_stick_x = getWidth() / 2 - correlated_x;
        position_stick_y = getHeight() / 2 - correlated_y;

        // Stay active even if we're back in the deadzone because we know the user is actively
        // giving analog stick input and we don't want to snap back into the deadzone.
        // We also release the deadzone if the user keeps the stick pressed for a bit to allow
        // them to make precise movements.
        stick_state = (stick_state == STICK_STATE.MOVED_ACTIVE ||
                eventTime - timeLastClick > timeoutDeadzone ||
                movement_radius > radius_dead_zone) ?
                STICK_STATE.MOVED_ACTIVE : STICK_STATE.MOVED_IN_DEAD_ZONE;

        //  trigger move event if state active
        if (stick_state == STICK_STATE.MOVED_ACTIVE) {
            notifyOnMovement(-correlated_x / complete, correlated_y / complete);
        }
    }

    @Override
    public boolean onElementTouchEvent(MotionEvent event) {
        // save last click state
        CLICK_STATE lastClickState = click_state;

        // get absolute way for each axis
        relative_x = -(getWidth() / 2 - event.getX());
        relative_y = -(getHeight() / 2 - event.getY());

        // get radius and angel of movement from center
        movement_radius = getMovementRadius(relative_x, relative_y);
        movement_angle = getAngle(relative_x, relative_y);

        // pass touch event to parent if out of outer circle
        if (movement_radius > radius_complete && !isPressed())
            return false;

        // chop radius if out of outer circle or near the edge
        if (movement_radius > (radius_complete - radius_analog_stick)) {
            movement_radius = radius_complete - radius_analog_stick;
        }

        // handle event depending on action
        switch (event.getActionMasked()) {
            // down event (touch event)
            case MotionEvent.ACTION_DOWN: {
                // set to dead zoned, will be corrected in update position if necessary
                stick_state = STICK_STATE.MOVED_IN_DEAD_ZONE;
                // check for double click
                if (lastClickState == CLICK_STATE.SINGLE &&
                        event.getEventTime() - timeLastClick <= timeoutDoubleClick) {
                    click_state = CLICK_STATE.DOUBLE;
                    notifyOnDoubleClick();
                } else {
                    click_state = CLICK_STATE.SINGLE;
                    notifyOnClick();
                }
                // reset last click timestamp
                timeLastClick = event.getEventTime();
                // set item pressed and update
                setPressed(true);
                break;
            }
            // up event (revoke touch)
            case MotionEvent.ACTION_CANCEL:
            case MotionEvent.ACTION_UP: {
                setPressed(false);
                break;
            }
        }

        if (isPressed()) {
            // when is pressed calculate new positions (will trigger movement if necessary)
            updatePosition(event.getEventTime());
        } else {
            stick_state = STICK_STATE.NO_MOVEMENT;
            notifyOnRevoke();

            // not longer pressed reset analog stick
            notifyOnMovement(0, 0);
        }
        // refresh view
        invalidate();
        // accept the touch event
        return true;
    }
}

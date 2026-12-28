export interface GamepadSnapshot {
  index: number;
  id: string;
  pressedButtons: number[];
  axes: number[];
}

export function readConnectedGamepads(): GamepadSnapshot[] {
  if (typeof navigator === "undefined" || typeof navigator.getGamepads !== "function") {
    return [];
  }
  const pads = navigator.getGamepads();
  const list: GamepadSnapshot[] = [];
  for (const pad of pads) {
    if (!pad) continue;
    const pressedButtons: number[] = [];
    pad.buttons.forEach((btn, idx) => {
      if (btn.pressed || btn.value > 0.5) {
        pressedButtons.push(idx);
      }
    });
    const axes = pad.axes.map((v) => Math.round(v * 100) / 100);
    list.push({ index: pad.index, id: pad.id, pressedButtons, axes });
  }
  return list;
}

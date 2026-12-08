import { render } from "@solidjs/web";

class Panel {
  static render(): number {
    return 2;
  }
}

export function mountPanel() {
  render();
  return Panel.render();
}

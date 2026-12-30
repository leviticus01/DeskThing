#pragma once

class AnimationScreen {
public:
  void play(int animNum, int frameDelay, int loopCount) {
    switch (animNum) {
      case 2:
        frames = anim2;
        frameCount = sizeof(anim2) / sizeof(anim2[0]);
        frameDelay = 25;
        loopCount = 1;
        break;
      case 1:
        frames = anim1;
        frameCount = sizeof(anim1) / sizeof(anim1[0]);
        loopCount = 1;
        break;
      default:
        frames = anim0;
        frameCount = sizeof(anim0) / sizeof(anim0[0]);
        break;
    }
    delayMs = frameDelay > 0 ? frameDelay : 1;
    loopsRemaining = loopCount > 0 ? loopCount : 1;
    frame = 0;
    lastFrame = millis();
    os_state = OS_STATE_ANIM;
    drawFrame();
  }

  // Finish only after the final frame has had its full display interval.
  bool tick() {
    if (os_state != OS_STATE_ANIM || millis() - lastFrame < delayMs) return false;
    lastFrame = millis();
    if (++frame == frameCount) {
      frame = 0;
      if (--loopsRemaining == 0) return true;
    }
    drawFrame();
    return false;
  }

private:
  void drawFrame() {
    display.clearDisplay();
    display.drawBitmap(0, 0, frames[frame], SCREEN_WIDTH, SCREEN_HEIGHT, 1);
    display.display();
  }
  const uint8_t** frames = nullptr;
  size_t frameCount = 0;
  size_t frame = 0;
  int loopsRemaining = 0;
  unsigned long delayMs = 1;
  unsigned long lastFrame = 0;
};

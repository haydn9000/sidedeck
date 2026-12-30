#pragma once

// The pages of tools that live in files of their own. Each is drawn once per frame; open...() comes before the first.
namespace tools {
void openMeter();
void drawMeter(float dt);
void openTuner();
void drawTuner(float dt);
void drawScapes();
void drawPassword();
void forgetPassword();
void drawConvert();
void drawTimer();
void drawStopwatch();
void drawFocus();
void drawWorkout();
void openCountdown();
void drawCountdown();
void drawBreathe(float dt);
void stopBreathing();
void openSubnet();
void drawSubnet();
void openCron();
void drawCron();
}  // namespace tools

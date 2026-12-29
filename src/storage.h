#pragma once
namespace storage {
void poll();
void scanStations();  // adds those in /radio.txt on the SD card
void scanMusic();  // slow with many files: not on the LVGL task
void scanNotes();
}  // namespace storage

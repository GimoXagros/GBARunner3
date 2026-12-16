# v0.2.3 replay evidence

Both columns show the original DS screens at the same frame in matching input replays. The lower screen is unused. Screenshots show progress through each scene. Audio comparisons use counters from the emulator.

| Replay point | v0.2.2 | v0.2.3 |
| --- | --- | --- |
| Lazarus save, delay 1, frame 3097 | ![Save complete](saved-022.png) | ![Save complete](saved-023.png) |
| Acrisia City, delay 3, frame 2355 | ![City banner](city-022.png) | ![Banner has cleared](city-023.png) |
| Lazarus grass, delay 3, frame 3367 | ![Battle opening](grass-022.png) | ![Wild Phanpy](grass-023.png) |
| Unbound High, delay 0, frame 6641 | ![Transition to battle](ace-022.png) | ![Ace and the player appear](ace-023.png) |

The grass encounter and opponent can vary. Measure from the first effect callback, excluding time spent walking. In the city replay, the delay is before leaving the building. In the grass replay, it is before walking right south of the tracks.

- [Lazarus saving](lazarus-save.csv) counts writes from the first through the last, inclusive. FIFO counters cover 40 extra frames before and after. The delay shifts the final confirmation.
- [Lazarus grass](lazarus-grass.csv) tracks the first grass HBlank callback through entry into battle processing. The longest unchanged run counts consecutive frames with equal sampled screen hashes during the effect. Planned pauses can contribute.
- [Unbound High](unbound-high.csv) covers the English (U) and Korean (K) games. The delay precedes the Ace encounter. VS active frames count frames ending with the callback installed. Time to battle includes the subsequent initialization. Repeats count nonzero DMA1 reads equal to the previous 16 bytes at the same source address during the VS window, the next 450 DS frames, then the remaining input sequence. The final window varies with progress. Both-channel out-of-range counts use 1,344 active bytes per channel. FIFO misses are counted separately.

[Build details, limitations and installation](../../custom-v0.2.3.md)

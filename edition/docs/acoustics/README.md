# Muse Radio · Desktop listening profiles

[Compare the curves offline](compare.html) · [Measured data](response.csv) · [EQ settings](presets.json) · [Test conditions](conditions.csv)

## B48 optional speaker calibration

[Setup and limits](../../recovery/B48.md) · [Measured changes](b48/comparison.png) · [UMIK-1 data](b48/desk.csv) · [Two microphone inputs](b48/microphones.csv)

The test compares both microphones against a single desk reference. That setup needed no correction. With a controlled peak, the external microphone measured a 2.97 dB reduction at 250 Hz after saving. Performance in other rooms remains to be measured.

## B47 measurements

[See the CPU and microphone results](../../recovery/B47.md#bench-results) · [Download the data](b47/)

## On the radio from B46 onward

Hold **✓** for 1.2 seconds. Open **Audio → Sound profile** and press the lower dial. Turn to compare the profiles, then press again to keep one. [Using Flat and saving a personal curve](../../recovery/B46.md)

## B45 speaker default

Open **System → Sound** in the local web interface or the USB configurator. Select a profile and click **Save sound settings**. To bypass both filters, clear **Enable 10-band equalizer** and **Loudness compensation** and save.

<img src="profiles.png" width="300" alt="B45 Sound controls with the Balanced profile selected and the Save sound settings button">

B45 offsets the Balanced filter loss by reducing codec attenuation by 4 dB on the built-in speakers at volume 1–94. The correction falls to zero at 100. At 36/100 the predicted midrange difference from bypass is **+0.23 dB** (−3.77 + 4). This is an estimate based on B44 data. The measured files below retain their original levels. See [routing, migration and verification](../../recovery/B45.md).

## Measurement reference

**One Muse Radio, one desk, 30 cm, firmware B44.** These profiles are starting points for nearby listening. The curves include the desk and the room. Production variation, other placements and listener preference still need testing.

![Measured bypass and Balanced responses, matched for average midrange level](balanced.png)

## Choose a sound

| Profile | Try it with | What changed at matched midrange level | Level at the same volume setting¹ |
| --- | --- | --- | ---: |
| **Balanced** | Music and everyday listening | +1.4 dB at 500 Hz, −2.0 dB at 2 kHz and +3.4 dB at 8 kHz | −3.8 dB |
| **Warm** | A fuller, softer presentation | +1.6 dB around 250–500 Hz and −2.3 dB at 2 kHz | −1.9 dB |
| **Speech** | News, podcasts and interviews | −3.3 dB at 250 Hz and about +1 dB at 2–4 kHz | −1.3 dB |

¹ Mean change from 250 Hz to 4 kHz on a log-frequency grid. The equalizer reserves headroom for positive gains. The comparison tool can offset this difference to show changes in tone. Level matching here is a plotting convention. Actual loudness depends on the program.

### Apply the settings

Open **System → Sound** in the local web interface. Note your current values first. On stock B44 enable the equalizer, turn **Loudness** off and enter one row from left to right. Choose **Save sound settings**. To undo, restore the previous gains and both checkboxes, then save.

| Gain in dB | 31 Hz | 62 Hz | 125 Hz | 250 Hz | 500 Hz | 1 kHz | 2 kHz | 4 kHz | 8 kHz | 16 kHz |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Balanced | 0 | 0 | 0 | −1 | +1 | 0 | −3 | 0 | +3 | 0 |
| Warm | 0 | 0 | 0 | +1 | +1 | 0 | −3 | −1 | +1 | 0 |
| Speech | 0 | 0 | −2 | −3 | 0 | +1 | +1 | +1 | +1 | 0 |

The controls shown above are from B45 in Chrome with simulated settings. The acoustic tests used the B44 sound API on a physical radio.

## Reading the results

The most repeatable features in this setup were a dip near 500 Hz and reduced output around 5–9 kHz. We limited boosts to 3 dB and did not try to fill every narrow notch. The low-frequency check showed a steep fall below roughly 180 Hz. Increasing the 31 Hz or 62 Hz sliders would consume headroom with little evidence of useful output.

For **Balanced**, we used a gentle downward slope of 1 dB per octave as a design reference. From 250 Hz to 10 kHz, the RMS deviation around this line fell from **2.78 dB to 1.73 dB** after removing the mean offset for each curve. This describes the fit at this position. It does not measure sound quality or preference. The other profiles have different listening goals. No listening panel ranked them. [Olive, Welti and McMullin](https://aes.org/publications/elibrary/elibrary-page/?id=17042) report substantial differences in preferred bass and treble levels among listeners.

## How we measured

- On 22 December 2026 the radio sat on a desk. The microphone capsule was approximately 30 cm away, facing the radio. Distance from walls and microphone height were not recorded. No anechoic or free-field claim is made.
- The miniDSP UMIK-1 used its individual [0° calibration file](https://www.minidsp.com/products/acoustic-measurement/umik-1?lang=en). Capture used WASAPI exclusive mode at 48 kHz, channel one. We interpolated the microphone response in dB on a log-frequency scale and subtracted it. No absolute SPL calibration, maximum output, distortion or directivity measurement was made.
- A local Lyrion Music Server played 16-bit, 48 kHz dual-mono FLAC test files. The Muse reported 48 kHz output and volume 36/100. LMS volume was 50. Loudness stayed off. The baseline had EQ off. For each profile we saved the gains on the actual unit, checked the readback and restored the baseline after the pass.
- Timing gaps affected the preliminary sweeps. We excluded them. Instead we repeated a 100 ms multitone with 161 frequencies from 70 Hz to 16 kHz, rounded to the nearest 10 Hz bin. We retained a cycle only when the correlation magnitude reached 0.20 and the markers before and after it were both 4,800 ± 1 samples away. This yielded **154 accepted cycles out of 790 generated** across nine full-band runs. Playback timing was intermittent. These measurements describe the stable portions only. The method cannot certify continuous playback.
- For each retained cycle we divided the magnitude spectrum by the reference at the excited bins. We took the median in dB across cycles, then the median across runs. Three bypass measurements and two per profile used different phases. For bypass, the median spread between the highest and lowest run from 180 Hz to 16 kHz was 0.10 dB. The 95th percentile was 0.41 dB. This checks repeatability at one position only.
- We kept bins from 180 Hz upward for the main curves. Smoothing uses a Gaussian with a full width at half maximum of one third octave on log frequency, renormalized at the edges. The output grid has 24 points per octave. Zero is the average smoothed bypass level from 250 Hz to 4 kHz. All exported curves share this reference.
- Two additional bass checks used more energy per low-frequency bin. Response estimates below 130 Hz varied, so the low-frequency file is exploratory. The repeat coherence column is the squared magnitude of the mean complex response divided by its mean squared magnitude. Acquisition and analysis were scripted. REW is optional for viewing.

## Files and reproduction

Download [compare.html](compare.html) and open it locally. Try switching **Match midrange levels** off. Use the arrow keys on the chart to inspect individual frequencies. It runs offline and cannot change your radio.

| File | Contents |
| --- | --- |
| [response.csv](response.csv) | Smoothed relative dB on a common reference |
| [runs.csv](runs.csv) | Individual unsmoothed run medians and median absolute deviations across accepted cycles |
| [conditions.csv](conditions.csv) | Levels, phase seeds, durations, retained cycles and capture peaks |
| [low-frequency-check.csv](low-frequency-check.csv) | Separate 50–270 Hz checks with complex averaging |
| [presets.json](presets.json) | Integer gains, band order and loudness setting |
| [measurement.py](measurement.py) | Generate test FLAC files and analyze a local recording at 48 kHz |
| [validate.py](validate.py) | Recreate the smoothed curves and verify the stated reference fit from the CSV files |

In [Room EQ Wizard](https://www.roomeqwizard.com/help/help_en-GB/html/dataimport.html) choose **File → Import Frequency Response** and load [Bypass](rew-bypass.txt), [Balanced](rew-balanced.txt), [Warm](rew-warm.txt) and [Speech](rew-speech.txt). Use a relative vertical scale around −15 to +6 dB with no extra smoothing. Each file contains frequency and magnitude only.

To check how well the default transfers to other listeners, repeat with several production units and microphone positions. Include a second desk, more distance and off-axis measurements. Compare the profiles at matched listening levels with music and speech.

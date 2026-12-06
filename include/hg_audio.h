#ifndef HG_AUDIO_H
#define HG_AUDIO_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* SFX Bank Identifiers matching Amiga miscsfx / moresfx / ex_effects */
#define HG_SFX_BANK_CHIP   0 /* Game/GameChip.dat (+0, 28,640 B): push, door, switch, footsteps, bump */
#define HG_SFX_BANK_FAST   1 /* Game/GameFast.dat (+0, 58,024 B): guns, empty click, reload, explosion */
#define HG_SFX_BANK_EXTRA  2 /* Game/ExtraSfx.dat (+0, 547,184 B): grunts, screams, lift, unlock, ricochet */

/* Initialize SDL2 44.1kHz stereo Paula + OctaMED MMD0 audio mixer.
 * If headless is true or no audio device is available, initializes silently as a no-op.
 */
bool hg_audio_init(bool headless);
void hg_audio_shutdown(void);

/* Register loaded CD32/OCS SFX banks (pointers must remain valid until shutdown) */
void hg_audio_set_banks(const uint8_t *chip_dat, size_t chip_sz,
                        const uint8_t *fast_dat, size_t fast_sz,
                        const uint8_t *extra_dat, size_t extra_sz);

/* Master volume controls (0..100) */
void hg_audio_set_sfx_volume(int vol_0_100);
void hg_audio_set_music_volume(int vol_0_100);
int  hg_audio_get_sfx_volume(void);
int  hg_audio_get_music_volume(void);

/* Play a 1-based IFF 8SVX sample from one of the 3 SFX banks on Paula channel (0..3).
 * vol_0_63: Amiga Paula volume 0..63; period: Amiga PAL period (3546895 / period Hz);
 * rand_jitter: 0 = exact period, 1 = +-64 jitter (play_ex_sfx_rand), 2 = +-256 jitter.
 */
bool hg_audio_has_sfx(int bank, int sample_1based);
void hg_audio_play_sfx(int bank, int sample_1based, int channel, int vol_0_63, int period, int rand_jitter);
void hg_audio_play_player_fire_sfx(int player_idx, int bank, int sample_1based, int channel, int vol_0_63, int period);
void hg_audio_stop_sfx_channel(int channel);
void hg_audio_stop_door_sfx(void);
void hg_audio_stop_all_sfx(void);

/* Ambient background loop (Channel 3): single IFF 8SVX buffer (Atmos/AtmosXX.sfx or Atmos/Water.sfx) */
void hg_audio_set_ambient(const uint8_t *iff_8svx, size_t sz, int vol_0_63, int period);
void hg_audio_stop_ambient(void);

/* OctaMED V3 (MMD0) Music Replayer (Front.dat, ChSelect.dat, World.dat, StaticXX.mod) */
bool hg_audio_play_music_mmd0(const uint8_t *mmd0_data, size_t mmd0_sz);
void hg_audio_stop_music(void);

/* 3D distance volume attenuation helper matching audio_dist (returns 0..63) */
int hg_audio_calc_3d_vol(int dx, int dy, int dz);

#endif /* HG_AUDIO_H */

#include "SoundEffects.h"

string loaded_sound_path = "";
const string SOUNDS_FOLDER = "sounds";
vector<Sound> loaded_sfx;
Sound error_sound = { 0 };

void load_sound_effects(string folder_path)
{
    SetMasterVolume(1.0f);
    if (folder_path == loaded_sound_path)
        return;

    for (Sound& sound : loaded_sfx)
        unload_sound_safe(sound);
    loaded_sfx.clear();

    if (folder_path == SOUNDS_FOLDER + "/off" || folder_path == "off" || !IsAudioDeviceReady())
    {
        loaded_sound_path = folder_path;
        return;
    }

    // Lazily load error sound only when sound is enabled and audio device is ready
    if (!IsSoundReady(error_sound))
    {
        unload_sound_safe(error_sound);
        string error_path = SOUNDS_FOLDER + "/error.wav";
        error_sound = load_wav_sound(error_path);
    }

    vector<string> wav_paths = directory_files(folder_path, ".wav");
    for (const string& file_path : wav_paths)
    {
        Sound sfx = load_wav_sound(file_path);
        if (IsSoundReady(sfx))
        {
            SetSoundVolume(sfx, 1.0f);
            loaded_sfx.push_back(sfx);
        }
    }
    // Always record attempted pack so broken/empty packs are not re-read from disk on every test restart
    loaded_sound_path = folder_path;
}

void unload_sound_effects()
{
    for (Sound& sound : loaded_sfx)
        unload_sound_safe(sound);
    loaded_sfx.clear();
    loaded_sound_path.clear();
    unload_sound_safe(error_sound);
}

void play_sound()
{
    if (loaded_sfx.empty())
        return;
    PlaySound(loaded_sfx[rand_int(0, loaded_sfx.size() - 1)]);
}

void play_error_sound()
{
    if (loaded_sfx.empty() || !IsSoundReady(error_sound))
        return;
    PlaySound(error_sound);
}

void set_error_volume(float volume)
{
    if (IsSoundReady(error_sound))
        SetSoundVolume(error_sound, clamp(volume, 0.0f, 1.0f));
}

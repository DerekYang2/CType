#include "WordList.h"
#include "jsonparser.h"
const string DICTIONARY_FOLDER = "languages";

static const vector<string> embedded_english_words = {
    "the", "be", "of", "and", "a", "to", "in", "he", "have", "it", "that", "for", "they", "I", "with", "as", "not", "on", "she", "at", "by", "this", "we", "you", "do", "but", "from", "or", "which", "one", "would", "all", "will", "there", "say", "who", "make", "when", "can", "more", "if", "no", "man", "out", "other", "so", "what", "time", "up", "go", "about", "than", "into", "could", "state", "only", "new", "year", "some", "take", "come", "these", "know", "see", "use", "get", "like", "then", "first", "any", "work", "now", "may", "such", "give", "over", "think", "most", "even", "find", "day", "also", "after", "way", "many", "must", "look", "before", "great", "back", "through", "long", "where", "much", "should", "well", "people", "down", "own", "just", "because", "good", "each", "those", "feel", "seem", "how", "high", "too", "place", "little", "world", "very", "still", "nation", "hand", "old", "life", "tell", "write", "become", "here", "show", "house", "both", "between", "need", "mean", "call", "develop", "under", "last", "right", "move", "thing", "general", "school", "never", "same", "another", "begin", "while", "number", "part", "turn", "real", "leave", "might", "want", "point", "form", "off", "child", "few", "small", "since", "against", "ask", "late", "home", "interest", "large", "person", "end", "open", "public", "follow", "during", "present", "without", "again", "hold", "govern", "around", "possible", "head", "consider", "word", "program", "problem", "however", "lead", "system", "set", "order", "eye", "plan", "run", "keep", "face", "fact", "group", "play", "stand", "increase", "early", "course", "change", "help", "line"
};

unordered_map<string, vector<string>> word_list({
    { "english", embedded_english_words }
});

static unordered_map<string, string> dictionary_paths;
static string active_disk_dictionary = "";

static void evict_active_disk_dictionary(const string& keep)
{
    if (!active_disk_dictionary.empty() && active_disk_dictionary != keep)
    {
        auto it = word_list.find(active_disk_dictionary);
        if (it != word_list.end())
        {
            it->second.clear();
            it->second.shrink_to_fit();
        }
        active_disk_dictionary.clear();
    }
}

static bool has_printable_ascii_token(const string& entry)
{
    bool has_non_space = false;
    for (unsigned char c : entry)
    {
        if (c < 32 || c > 126)
            return false;
        if (c != ' ')
            has_non_space = true;
    }
    return has_non_space;
}

void init_dictionary_names()
{
    vector<string> json_files = directory_files(DICTIONARY_FOLDER, ".json");
    for (const string& filepath : json_files)
    {
        size_t slash = filepath.find_last_of('/');
        string filename = (slash == string::npos) ? filepath : filepath.substr(slash + 1);
        size_t dot = filename.find_last_of('.');
        string name = (dot == string::npos) ? filename : filename.substr(0, dot);
        replace(name.begin(), name.end(), '_', ' ');
        dictionary_paths[name] = filepath;
        word_list[name].clear();
    }
}

void load_dictionary(string list_name)
{
    auto existing = word_list.find(list_name);
    if (existing != word_list.end() && !existing->second.empty())
    {
        // Switching back to an already-resident dictionary (e.g. embedded english) still evicts any previous disk dictionary
        evict_active_disk_dictionary(list_name);
        return;
    }

    vector<string> loaded;
    auto it = dictionary_paths.find(list_name);
    if (it != dictionary_paths.end())
    {
        string raw = readFile(it->second);
        if (!raw.empty())
        {
            RSJresource dictionary(raw);
            vector<string> parsed = dictionary["words"].as_vector<string>();
            loaded.reserve(parsed.size());
            for (string& w : parsed)
            {
                if (has_printable_ascii_token(w))
                    loaded.push_back(std::move(w));
            }
        }
    }

    if (loaded.empty())
    {
        if (list_name == "english")
        {
            evict_active_disk_dictionary("english");
            word_list["english"] = embedded_english_words;
        }
        return;
    }

    // Evict previously loaded disk-backed dictionary only after validated replacement succeeds
    evict_active_disk_dictionary(list_name);
    word_list[list_name] = std::move(loaded);
    active_disk_dictionary = list_name;
}

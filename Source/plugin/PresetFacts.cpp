// What a preset is, apart from its sound: the artist, the album, the year and, for a bass, the way of playing.
//
// The track lists are published facts (looked up on 2026-12-26: the artists' and albums' pages of Wikipedia, for Slowdive
// MusicBrainz; Hyukoh, Men I Trust and Parasol on 2026-12-27). They say what an album holds, not what the app has. Titles are written as the presets bear them.
#include "StarterRigs.h"

#include <algorithm>
#include <map>

const std::vector<Album>& albums()
{
    static const std::vector<Album> all {
        { "Slowdive", "Just for a Day", 1991, "Spanish Air|Celia's Dream|Catch the Breeze|Ballad of Sister Sue|Erik's Song|Waves|Brighter|The Sadman|Primal" },
        { "Slowdive", "Souvlaki", 1993, "Alison|Machine Gun|40 Days|Sing|Here She Comes|Souvlaki Space Station|When the Sun Hits|Altogether|Melon Yellow|Dagger" },
        { "Slowdive", "Pygmalion", 1995, "Rutti|Crazy for You|Miranda|Trellisaze|Cello|J's Heaven|Visions of LA|Blue Skied an' Clear|All of Us" },
        { "Slowdive", "Slowdive", 2017, "Slomo|Star Roving|Don't Know Why|Sugar for the Pill|Everyone Knows|No Longer Making Time|Go Get It|Falling Ashes" },
        { "Slowdive", "everything is alive", 2023, "shanty|prayer remembered|alife|andalucia plays|kisses|skin in the game|chained to a cloud|the slab" },

        { "Radiohead", "Pablo Honey", 1993, "You|Creep|How Do You?|Stop Whispering|Thinking About You|Anyone Can Play Guitar|Ripcord|Vegetable|Prove Yourself|I Can't|Lurgee|Blow Out" },
        { "Radiohead", "The Bends", 1995, "Planet Telex|The Bends|High and Dry|Fake Plastic Trees|Bones|(Nice Dream)|Just|My Iron Lung|Bullet Proof..I Wish I Was|Black Star|Sulk|Street Spirit (Fade Out)" },
        { "Radiohead", "OK Computer", 1997, "Airbag|Paranoid Android|Subterranean Homesick Alien|Exit Music (For a Film)|Let Down|Karma Police|Fitter Happier|Electioneering|Climbing Up the Walls|No Surprises|Lucky|The Tourist" },
        { "Radiohead", "Kid A", 2000, "Everything in Its Right Place|Kid A|The National Anthem|How to Disappear Completely|Treefingers|Optimistic|In Limbo|Idioteque|Morning Bell|Motion Picture Soundtrack" },
        { "Radiohead", "Amnesiac", 2001, "Packt Like Sardines in a Crushd Tin Box|Pyramid Song|Pulk/Pull Revolving Doors|You and Whose Army?|I Might Be Wrong|Knives Out|Morning Bell/Amnesiac|Dollars and Cents|Hunting Bears|Like Spinning Plates|Life in a Glasshouse" },
        { "Radiohead", "Hail to the Thief", 2003, "2 + 2 = 5|Sit Down. Stand Up|Sail to the Moon|Backdrifts|Go to Sleep|Where I End and You Begin|We Suck Young Blood|The Gloaming|There, There|I Will|A Punchup at a Wedding|Myxomatosis|Scatterbrain|A Wolf at the Door" },
        { "Radiohead", "In Rainbows", 2007, "15 Step|Bodysnatchers|Nude|Weird Fishes / Arpeggi|All I Need|Faust Arp|Reckoner|House of Cards|Jigsaw Falling into Place|Videotape" },
        { "Radiohead", "The King of Limbs", 2011, "Bloom|Morning Mr Magpie|Little by Little|Feral|Lotus Flower|Codex|Give Up the Ghost|Separator" },
        { "Radiohead", "A Moon Shaped Pool", 2016, "Burn the Witch|Daydreaming|Decks Dark|Desert Island Disk|Ful Stop|Glass Eyes|Identikit|The Numbers|Present Tense|Tinker Tailor Soldier Sailor Rich Man Poor Man Beggar Man Thief|True Love Waits" },

        { "Mac DeMarco", "2", 2012, "Cooking Up Something Good|Dreaming|Freaking Out the Neighborhood|Annie|Ode to Viceroy|Robson Girl|The Stars Keep On Calling My Name|My Kind of Woman|Boe Zaah|Sherrill|Still Together" },
        { "Mac DeMarco", "Salad Days", 2014, "Salad Days|Blue Boy|Brother|Let Her Go|Goodbye Weekend|Let My Baby Stay|Passing Out Pieces|Treat Her Better|Chamber of Reflection|Go Easy|Jonny's Odyssey" },
        { "Mac DeMarco", "Another One", 2015, "The Way You'd Love Her|Another One|No Other Heart|Just to Put Me Down|A Heart Like Hers|I've Been Waiting for Her|Without Me|My House by the Water" },
        { "Mac DeMarco", "This Old Dog", 2017, "My Old Man|This Old Dog|Baby You're Out|For the First Time|One Another|Still Beating|Sister|Dreams from Yesterday|A Wolf Who Wears Sheeps Clothes|One More Love Song|On the Level|Moonlight on the River|Watching Him Fade Away" },
        { "Mac DeMarco", "Here Comes the Cowboy", 2019, "Here Comes the Cowboy|Nobody|Finally Alone|Little Dogs March|Preoccupied|Choo Choo|K|Heart to Heart|Hey Cowgirl|On the Square|All of Our Yesterdays|Skyless Moon|Baby Bye Bye" },
        { "Mac DeMarco", "Five Easy Hot Dogs", 2023, "Gualala|Gualala 2|Crescent City|Portland|Portland 2|Victoria|Vancouver|Vancouver 2|Vancouver 3|Edmonton|Edmonton 2|Chicago|Chicago 2|Rockaway" },
        { "Mac DeMarco", "Guitar", 2025, "Shining|Sweeter|Phantom|Nightmare|Terror|Rock and Roll|Home|Nothing at All|Punishment|Knockin'|Holy|Rooster" },

        { "King Krule", "6 Feet Beneath the Moon", 2013, "Easy Easy|Border Line|Has This Hit?|Foreign 2|Ceiling|Baby Blue|Cementality|A Lizard State|Will I Come|Ocean Bed|Neptune Estate|The Krockadile|Out Getting Ribs|Bathed in Grey" },
        { "King Krule", "A New Place 2 Drown", 2015, "Any God of Yours|Swell|Arise Dear Brother|Ammi Ammi|Buffed Sky|Sex With Nobody|Eye's Drift|The Sea Liner MK 1|Empty Vessels|New Builds|Dull Boys|Thames Water" },
        { "King Krule", "The OOZ", 2017, "Biscuit Town|The Locomotive|Dum Surfer|Slush Puppy|Bermondsey Bosom (Left)|Logos|Sublunary|Lonely Blue|Cadet Limbo|Emergency Blimp|Czech One|A Slide In (New Drugs)|Vidual|Bermondsey Bosom (Right)|Half Man Half Shark|The Cadet Leaps|The Ooz|Midnight 01 (Deep Sea Diver)|La Lune" },
        { "King Krule", "Man Alive!", 2020, "Cellular|Supermarché|Stoned Again|Comet Face|The Dream|Perfecto Miserable|Alone, Omen 3|Slinky|Airport Antenatal Airplane|(Don't Let the Dragon) Draag On|Theme for the Cross|Underclass|Energy Fleets|Please Complete Thee" },
        { "King Krule", "Space Heavy", 2023, "Flimsier|Pink Shell|Seaforth|That Is My Life, That Is Yours|Tortoise of Independency|Empty Stomach Space Cadet|Flimsy|Hamburgerphobia|From the Swamp|Seagirl|Our Vacuum|Space Heavy|When Vanishing|If Only It Was Warmth|Wednesday Overcast" },

        { "John Mayer", "Room for Squares", 2001, "No Such Thing|Why Georgia|My Stupid Mouth|Your Body Is a Wonderland|Neon|City Love|83|3x5|Love Song for No One|Back to You|Great Indoors|Not Myself|St. Patrick's Day" },
        { "John Mayer", "Heavier Things", 2003, "Clarity|Bigger Than My Body|Something's Missing|New Deep|Come Back to Bed|Home Life|Split Screen Sadness|Daughters|Only Heart|Wheel" },
        { "John Mayer", "Continuum", 2006, "Waiting on the World to Change|I Don't Trust Myself (With Loving You)|Belief|Gravity|The Heart of Life|Vultures|Stop This Train|Slow Dancing in a Burning Room|Bold as Love|Dreaming with a Broken Heart|In Repair|I'm Gonna Find Another You" },
        { "John Mayer", "Battle Studies", 2009, "Heartbreak Warfare|All We Ever Do Is Say Goodbye|Half of My Heart|Who Says|Perfectly Lonely|Assassin|Crossroads|War of My Life|Edge of Desire|Do You Know Me|Friends, Lovers or Nothing" },
        { "John Mayer", "Born and Raised", 2012, "Queen of California|The Age of Worry|Shadow Days|Speak for Me|Something Like Olivia|Born and Raised|If I Ever Get Around to Living|Love Is a Verb|Walt Grace's Submarine Test, January 1967|Whiskey, Whiskey, Whiskey|A Face to Call Home|Born and Raised (Reprise)" },
        { "John Mayer", "Paradise Valley", 2013, "Wildfire|Dear Marie|Waitin' On the Day|Paper Doll|Call Me the Breeze|Who You Love|I Will Be Found (Lost at Sea)|Wildfire (Reprise)|You're No One 'Til Someone Lets You Down|Badge and Gun|On the Way Home" },
        { "John Mayer", "The Search for Everything", 2017, "Still Feel Like Your Man|Emoji of a Wave|Helpless|Love on the Weekend|In the Blood|Changing|Theme from \"The Search for Everything\"|Moving On and Getting Over|Never on the Day You Leave|Rosie|Roll It on Home|You're Gonna Live Forever in Me" },
        { "John Mayer", "Sob Rock", 2021, "Last Train Home|Shouldn't Matter but It Does|New Light|Why You No Love Me|Wild Blue|Shot in the Dark|I Guess I Just Feel Like|Til the Right One Comes|Carry Me Away|All I Want Is to Be with You" },

        { "Hyukoh", "20", 2014, "Lonely|Feels Like Roller-Coaster Ride|Ohio|Wi Ing Wi Ing|Our Place|I Have No Hometown" },
        { "Hyukoh", "22", 2015, "Settled Down|Comes and Goes|Big Bird|Mer|Hooka|Gondry" },
        { "Hyukoh", "23", 2017, "TOMBOY|Burning Youth|Tokyo Inn|Leather Jacket|2002WorldCup|Jesus Lived in a Motel Room|Wanli|Die Alone|Reserved Seat|Simon|Paul|Surf Boy" },
        { "Hyukoh", "24: How to find true love and happiness", 2018, "Graduation|Sky World|LOVE YA!|Citizen Kane|Gang Gang Schiele|Goodbye Seoul" },
        { "Hyukoh", "Through Love", 2020, "Help|Hey Sun|Silverhair Express|Flat Dog|World of the Forgotten|New Born" },
        { "Hyukoh", "AAA (with Sunset Rollercoaster)", 2024, "Kite War|Y|Antenna|Glue|Young Man|Do Nothing|Aaaannnnteeeeennnaaaaaa|2F" },
        { "Men I Trust", "Lauren", 2016, "Lauren" },
        { "Men I Trust", "Humming Man", 2016, "Humming Man" },
        { "Men I Trust", "Oncle Jazz", 2019, "Oncle Jazz|Norton Commander|Days Go By|Tailwhip|Found Me|Numb|Say Can You Hear|All Night|I Hope to Be Around|Dorian|Pines|Slap Pie|Fiero GT|Seven|Show Me How|Alright|You Deserve This|Pierre|Air|Porcelain|Poodle of Mud|Something in Water|Tailwhip Revisited|Poplar Tree" },
        { "Men I Trust", "Untourable Album", 2021, "Organon|Oh Dove|Sugar|Sorbitol|Tree Among Shrubs|Before Dawn|Serenade of Water|5 AM Waltz|Always Lone|Ante Meridiem|Lifelong Song|Shoulders|Beluga" },
        { "Men I Trust", "Billie Toppy", 2022, "Billie Toppy" },
        { "Men I Trust", "Equus Asinus", 2025, "I Come With Mud|All My Candles|Bethlehem|Frost Bite|Heavenly Flow|The Landkeeper|Purple Box|Paul's Theme|Girl (2025)|Burrow|Unlike Anything|I Don't Like Music|Moon 2|What Matters Most" },
        { "Men I Trust", "Equus Caballus", 2025, "To Ease You|Come Back Down|Hard to See|Ring of Past|Another Stone|Husk|Carried Away|Where I Sit|The Better Half|Worn Down" },
        { "Parasol", "Parasol", 2014, "Suddenly|Pretend|Drive|Pan" },
        { "Parasol", "Someday", 2015, "At the Court|The Bait|Pretend|Your Posture|Sitting on a Broken Chair|Ant's Night|Billy|Rotten Milk|Someday" },
        { "Parasol", "A Nothing", 2017, "A Nothing|The Man by the Well|Road Back from the Racetrack|Festival in Mirage|First Meeting|Hiking Club|Mafia|Interval|Pillow and Ceiling|Sermon" },
        { "Jimi Hendrix", "Are You Experienced", 1967, "Foxy Lady|Manic Depression|Red House|Can You See Me|Love or Confusion|I Don't Live Today|May This Be Love|Fire|3rd Stone from the Sun|Remember|Are You Experienced|Purple Haze|Hey Joe|The Wind Cries Mary" },
        { "Jimi Hendrix", "Axis: Bold as Love", 1967, "EXP|Up from the Skies|Spanish Castle Magic|Wait Until Tomorrow|Ain't No Telling|Little Wing|If 6 Was 9|You've Got Me Floating|Castles Made of Sand|She's So Fine|One Rainy Wish|Little Miss Lover|Bold as Love" },
        { "Jimi Hendrix", "Electric Ladyland", 1968, "... And the Gods Made Love|Have You Ever Been (To Electric Ladyland)|Crosstown Traffic|Voodoo Chile|Little Miss Strange|Long Hot Summer Night|Come On (Part 1)|Gypsy Eyes|Burning of the Midnight Lamp|Rainy Day, Dream Away|1983... (A Merman I Should Turn to Be)|Moon, Turn the Tides... Gently Gently Away|Still Raining, Still Dreaming|House Burning Down|All Along the Watchtower|Voodoo Child (Slight Return)" },
        { "Jimi Hendrix", "Band of Gypsys", 1970, "Who Knows|Machine Gun|Changes|Power to Love|Message of Love|We Gotta Live Together" },
        { "Stevie Ray Vaughan", "Texas Flood", 1983, "Love Struck Baby|Pride and Joy|Texas Flood|Tell Me|Testify|Rude Mood|Mary Had a Little Lamb|Dirty Pool|I'm Cryin'|Lenny" },
        { "Stevie Ray Vaughan", "Couldn't Stand the Weather", 1984, "Scuttle Buttin'|Couldn't Stand the Weather|The Things (That) I Used to Do|Voodoo Child (Slight Return)|Cold Shot|Tin Pan Alley" },
        { "Stevie Ray Vaughan", "Soul to Soul", 1985, "Say What!|Lookin' Out the Window|Look at Little Sister|Ain't Gone 'n' Give Up on Love|Gone Home|Change It|You'll Be Mine|Empty Arms|Come On (Part III)|Life Without You" },
        { "Stevie Ray Vaughan", "In Step", 1989, "The House Is Rockin'|Crossfire|Tightrope|Let Me Love You Baby|Leave My Girl Alone|Travis Walk|Wall of Denial|Scratch-N-Sniff|Love Me Darlin'|Riviera Paradise" },
        { "Nirvana", "Bleach", 1989, "Blew|Floyd the Barber|About a Girl|School|Love Buzz|Paper Cuts|Negative Creep|Scoff|Swap Meet|Mr. Moustache|Sifting" },
        { "Nirvana", "Nevermind", 1991, "Smells Like Teen Spirit|In Bloom|Come as You Are|Breed|Lithium|Polly|Territorial Pissings|Drain You|Lounge Act|Stay Away|On a Plain|Something in the Way" },
        { "Nirvana", "In Utero", 1993, "Serve the Servants|Scentless Apprentice|Heart-Shaped Box|Rape Me|Frances Farmer Will Have Her Revenge on Seattle|Dumb|Very Ape|Milk It|Pennyroyal Tea|Radio Friendly Unit Shifter|tourette's|All Apologies" },
        { "Nirvana", "MTV Unplugged in New York", 1994, "The Man Who Sold the World" },
        { "The Strokes", "Is This It", 2001, "Is This It|The Modern Age|Soma|Barely Legal|Someday|Alone, Together|Last Nite|Hard to Explain|New York City Cops|Trying Your Luck|Take It or Leave It" },
        { "The Strokes", "Room on Fire", 2003, "What Ever Happened?|Reptilia|Automatic Stop|12:51|You Talk Way Too Much|Between Love & Hate|Meet Me in the Bathroom|Under Control|The Way It Is|The End Has No End|I Can't Win" },
        { "The Strokes", "First Impressions of Earth", 2006, "You Only Live Once|Juicebox|Heart in a Cage|Razorblade|On the Other Side|Vision of Division|Ask Me Anything|Electricityscape|Killing Lies|Fear of Sleep|15 Minutes|Ize of the World|Evening Sun|Red Light" },
        { "The Strokes", "Angles", 2011, "Machu Picchu|Under Cover of Darkness|Two Kinds of Happiness|You're So Right|Taken for a Fool|Games|Call Me Back|Gratisfaction|Metabolism|Life Is Simple in the Moonlight" },
        { "The Strokes", "The New Abnormal", 2020, "The Adults Are Talking|Selfless|Brooklyn Bridge to Chorus|Bad Decisions|Eternal Summer|At the Door|Why Are Sundays So Depressing|Not the Same Anymore|Ode to the Mets" } };
    return all;
}

namespace
{
// The ways into the basses. "record": nothing but level and tone between the string and the desk.
const std::map<std::string, const char*>& bassWays()
{
    static const std::map<std::string, const char*> all {
        { "Plain Cable", "record finger" }, { "Level Walk", "record finger" }, { "Caught Pops", "record finger slap" }, { "Thumb First", "record slap" }, { "Popped Strings", "record slap" }, { "Two Hands Down", "record finger" },
        { "Fifth String Down", "finger" }, { "Eighths Below", "finger" }, { "Dropped Pick", "pick" }, { "Felt Soul", "finger" }, { "Bubblegum Pick", "pick" }, { "Island Weight", "finger" },
        { "Second Album Pick", "pick" }, { "Fast Downstrokes", "pick drive" }, { "Slow Van Heavy", "pick drive" }, { "Stop on the One", "pick drive" }, { "Bridge of Iron", "finger drive" }, { "Wire Brush", "pick drive" },
        { "Rubber Mothership", "finger slap" }, { "Narrow Chapel", "finger" }, { "Answering Echo", "finger" }, { "Three Note Bloom", "finger" }, { "Cellar Octave", "finger" }, { "Neon Upper Lip", "finger" },
        { "Round Low", "finger" }, { "Two-Layer Drive", "drive" }, { "Firm Fingers", "finger" }, { "Rubber Filter", "finger" }, { "Sliding Song", "finger" }, { "Mud Fuzz", "drive" },
        { "Fretless Moon", "finger" }, { "Red Slap Engine", "slap drive" }, { "Northern Growl", "finger drive" }, { "Event Engine", "drive" }, { "Coiled Current", "pick drive" }, { "Thumb Electric", "slap" }, { "Basement Groove", "finger" },
        { "Nude", "finger" }, { "Blue Boy", "finger" }, { "The Ooz", "finger" }, { "The Less I Know the Better", "pick" }, { "Hysteria", "drive" }, { "Around the World", "finger drive" },
        { "Deeper Deeper", "finger slap drive" }, { "JPOP Xfile", "pick drive" }, { "Shuraba (adult ver.)", "finger" }, { "Byoushin wo Kamu", "finger slap" }, { "Nouriue no Cracker", "finger" },
        { "Comes and Goes Bass", "finger" }, { "New Born", "finger drive" }, { "The Sadman", "finger" }, { "Machine Gun Bass", "finger" }, { "Here She Comes", "finger" }, { "Souvlaki Space Station Bass", "finger" }, { "skin in the game", "finger drive" }, { "One Bass, Two Parts", "drive finger" } };
    return all;
}

// "After Jimi Hendrix: ...", "Kessoku Band: ...", or a group that is an artist.
std::string artistOf (const StarterRig& s)
{
    const auto one = [&] (std::initializer_list<const char*> list, const std::string& what) { return std::any_of (list.begin(), list.end(), [&] (auto* x) { return what == x; }); };
    if (s.name == "Glide and Blur") return "My Bloody Valentine";
    if (one ({ "Slowdive", "Radiohead", "Mac DeMarco", "King Krule", "John Mayer", "Hyukoh", "Men I Trust", "Parasol", "Jimi Hendrix", "Stevie Ray Vaughan", "Nirvana", "The Strokes", "Arctic Monkeys", "Silica Gel" }, s.group)) return s.group;
    const bool after = s.description.starts_with ("After "); if (! after && ! one ({ "Famous Tones", "J-rock", "More artists", "Famous Bass" }, s.group)) return {};
    const auto colon = s.description.find (':'); if (colon == std::string::npos || colon >= 40) return {};
    auto w = s.description.substr (after ? 6 : 0, colon - (after ? 6 : 0)); w = w.substr (0, w.find (','));
    return one ({ "Keys", "Bass", "Acoustic pickup", "modern djent" }, w) ? std::string() : w;
}
} // namespace

void presetFacts (std::vector<StarterRig>& all)
{
    for (auto& s : all)
    {
        s.artist = artistOf (s); if (const auto w = bassWays().find (s.name); w != bassWays().end()) s.ways = w->second;
        if (s.artist.empty()) continue;
        static const char* const korean[] { "Hyukoh", "Parasol", "Silica Gel", "wave to earth", "SE SO NEON", "The Black Skirts" };
        s.place = s.group == "J-rock" ? "Japan" : std::any_of (std::begin (korean), std::end (korean), [&] (auto* k) { return s.artist == k; }) ? "Korea" : "";
        // The bass or the keys of a song that has a preset for the guitar as well bear its name and a word for what plays.
        auto song = s.name; for (const std::string_view part : { " Bass", " Synth", " Keys", " Lead" }) if (song.ends_with (part)) { song.resize (song.size() - part.size()); break; }
        if (const auto who = " (" + s.artist + ")"; song.ends_with (who)) song.resize (song.size() - who.size());      // two songs of one name
        for (const auto& a : albums()) if (s.artist == a.artist)
        {
            const std::string songs = a.songs; size_t from = 0;
            for (int n = 1; from <= songs.size(); ++n)
            {
                const auto to = std::min (songs.find ('|', from), songs.size()); if (songs.compare (from, to - from, song) == 0) { s.album = a.title; s.year = a.year; s.track = n; }
                from = to + 1;
            }
        }
    }
}

#pragma once

#include <cstdint>
#include <string_view>

namespace birds3d {

enum class Form {
    pipit, thrush, finch, sparrow, warbler, creeper, flycatcher, wren, kinglet,
    vireo, nuthatch, blackbird, corvid, jay, swallow, woodpecker, kingfisher,
    hummingbird, duck, shorebird, turkey, rhea, penguin, flamingo, toucan, ibis, lapwing, raptor, darter, goose, nightjar, crane, owl, petrel, parrot, cockatoo, peacock, cuckoo, swan
};

// Dimensions are art-directed in local model units, relative to the sternum.
// Each entry controls the mesh as well as the cadence of its animation.
struct Profile {
    const char* scientific;
    const char* common;
    Form form;
    float bodyLength, tail, bill, span, beats;
    std::uint32_t plumage, breast;
};
inline constexpr Profile profiles[] = {
    {"Rhea americana","Greater Rhea",Form::rhea,.74f,.20f,.22f,.52f,.93f,0x9d9484,0xcdc6ab},
    {"Spheniscus magellanicus","Magellanic Penguin",Form::penguin,.58f,.19f,.30f,.66f,1.16f,0x273843,0xece4cf},
    {"Phoenicopterus ruber","American Flamingo",Form::flamingo,.65f,.24f,.40f,1.59f,1.07f,0xe78376,0xf5b6a1},
    {"Ramphastos toco","Toco Toucan",Form::toucan,.56f,.83f,.86f,.98f,1.93f,0x26343d,0xf9e9be},
    {"Eudocimus ruber","Scarlet Ibis",Form::ibis,.58f,.28f,.65f,1.43f,1.42f,0xdb5847,0xef8065},
    {"Theristicus melanopis","Black-faced Ibis",Form::ibis,.65f,.32f,.55f,1.57f,1.18f,0x747b77,0xd3ad75},
    {"Vanellus chilensis","Southern Lapwing",Form::lapwing,.53f,.33f,.25f,1.14f,2.10f,0x888f83,0xe2d8c0},

    {"Corvus brachyrhynchos","American Crow",Form::corvid,.60f,.62f,.36f,1.42f,1.80f,0x35424b,0x3d4547},
    {"Anthus rubescens","American Pipit",Form::pipit,.47f,.50f,.20f,.94f,3.17f,0x958875,0xd4bd97},
    {"Turdus migratorius","American Robin",Form::thrush,.56f,.52f,.23f,1.10f,2.48f,0x726f65,0xcf8055},
    {"Setophaga coronata","Yellow-rumped Warbler",Form::warbler,.42f,.45f,.17f,.93f,3.37f,0x647581,0xdcc86f},
    {"Hirundo rustica","Barn Swallow",Form::swallow,.47f,.81f,.12f,1.28f,2.88f,0x365875,0xbc8058},
    {"Megaceryle alcyon","Belted Kingfisher",Form::kingfisher,.53f,.38f,.54f,1.06f,2.35f,0x617e92,0xe5e1c7},
    {"Pica hudsonia","Black-billed Magpie",Form::corvid,.53f,1.15f,.27f,1.09f,2.03f,0x263d49,0xe6e2d0},
    {"Pheucticus melanocephalus","Black-headed Grosbeak",Form::finch,.53f,.43f,.28f,1.02f,2.65f,0x423e3a,0xdc975a},
    {"Euphagus cyanocephalus","Brewer's Blackbird",Form::blackbird,.53f,.54f,.26f,1.04f,2.70f,0x41515c,0x555365},
    {"Selasphorus platycercus","Broad-tailed Hummingbird",Form::hummingbird,.35f,.35f,.45f,.76f,8.3f,0x557e63,0xbb5268},
    {"Nucifraga columbiana","Clark's Nutcracker",Form::corvid,.56f,.43f,.37f,1.14f,2.15f,0x849093,0xbabeb6},
    {"Corvus corax","Common Raven",Form::corvid,.68f,.75f,.45f,1.65f,1.37f,0x293945,0x394354},
    {"Junco hyemalis","Dark-eyed Junco",Form::sparrow,.46f,.48f,.16f,.96f,3.06f,0x677074,0xdad8c7},
    {"Dryobates pubescens","Downy Woodpecker",Form::woodpecker,.45f,.45f,.23f,.93f,3.01f,0x343d3e,0xf3ebd8},
    {"Sturnus vulgaris","European Starling",Form::blackbird,.54f,.30f,.27f,1.08f,2.91f,0x45545b,0x536b63},
    {"Regulus satrapa","Golden-crowned Kinglet",Form::kinglet,.36f,.36f,.13f,.79f,3.94f,0x8c9677,0xcac7a4},
    {"Leuconotopicus villosus","Hairy Woodpecker",Form::woodpecker,.52f,.54f,.37f,1.09f,2.52f,0x374048,0xe5dfcb},
    {"Catharus guttatus","Hermit Thrush",Form::thrush,.50f,.56f,.19f,1.01f,2.93f,0x978166,0xf0d5ab},
    {"Troglodytes aedon","House Wren",Form::wren,.39f,.47f,.23f,.82f,3.60f,0x9c805f,0xd0b291},
    {"Sialia currucoides","Mountain Bluebird",Form::thrush,.50f,.50f,.19f,1.09f,2.89f,0x588dac,0x9fc4cb},
    {"Poecile gambeli","Mountain Chickadee",Form::kinglet,.41f,.50f,.13f,.88f,3.47f,0x788280,0xd8d3ba},
    {"Colaptes auratus","Northern Flicker",Form::woodpecker,.59f,.63f,.36f,1.17f,2.21f,0xa18b68,0xd9c8a0},
    {"Contopus cooperi","Olive-sided Flycatcher",Form::flycatcher,.51f,.40f,.25f,1.14f,2.69f,0x747d74,0xbdbdb0},
    {"Spinus pinus","Pine Siskin",Form::finch,.40f,.40f,.19f,.91f,3.56f,0x8d806c,0xd1bc87},
    {"Sitta pygmaea","Pygmy Nuthatch",Form::nuthatch,.39f,.21f,.23f,.84f,3.61f,0x708185,0xd2c4a9},
    {"Sitta canadensis","Red-breasted Nuthatch",Form::nuthatch,.42f,.24f,.25f,.89f,3.36f,0x69808b,0xd2a076},
    {"Corthylio calendula","Ruby-crowned Kinglet",Form::kinglet,.38f,.39f,.14f,.83f,3.80f,0x889476,0xd3d1ac},
    {"Passerculus sandwichensis","Savannah Sparrow",Form::sparrow,.44f,.35f,.16f,.94f,3.24f,0x9b876a,0xdecaa7},
    {"Melospiza melodia","Song Sparrow",Form::sparrow,.48f,.54f,.19f,.94f,3.05f,0x94795e,0xd7c3a5},
    {"Actitis macularius","Spotted Sandpiper",Form::shorebird,.48f,.27f,.31f,1.01f,2.97f,0x938d77,0xe8ddbd},
    {"Cyanocitta stelleri","Steller's Jay",Form::jay,.57f,.72f,.29f,1.15f,2.15f,0x41698c,0x597b92},
    {"Catharus ustulatus","Swainson's Thrush",Form::thrush,.50f,.48f,.21f,1.05f,2.81f,0x91846f,0xdcc8a3},
    {"Tachycineta thalassina","Violet-green Swallow",Form::swallow,.43f,.41f,.11f,1.26f,3.16f,0x578779,0xe3e6cc},
    {"Piranga ludoviciana","Western Tanager",Form::finch,.52f,.45f,.23f,1.07f,2.77f,0x716e53,0xe6c464},
    {"Contopus sordidulus","Western Wood-pewee",Form::flycatcher,.47f,.47f,.22f,1.04f,3.05f,0x828779,0xcecbb1},
    {"Sitta carolinensis","White-breasted Nuthatch",Form::nuthatch,.46f,.26f,.29f,.98f,3.13f,0x697e8a,0xe1dfd1},
    {"Zonotrichia leucophrys","White-crowned Sparrow",Form::sparrow,.49f,.58f,.20f,.99f,2.92f,0x92816c,0xc4c4b4},
    {"Meleagris gallopavo","Wild Turkey",Form::turkey,.72f,.65f,.22f,1.55f,1.71f,0x695c51,0x8c7762},
    {"Gallinago delicata","Wilson's Snipe",Form::shorebird,.51f,.32f,.60f,1.12f,2.71f,0x8f7958,0xd1bc96},
    {"Cardellina pusilla","Wilson's Warbler",Form::warbler,.40f,.48f,.15f,.84f,3.59f,0x8f995e,0xe9d16c},
    {"Pavo cristatus","Indian Peafowl",Form::peacock,.66f,1.52f,.22f,1.46f,1.76f,0x447c6b,0x396c91},
    {"Cuculus canorus","Common Cuckoo",Form::cuckoo,.51f,.78f,.24f,1.22f,2.45f,0x738592,0xded7c4},
    {"Bubo bubo","Eurasian Eagle-Owl",Form::owl,.73f,.48f,.21f,1.69f,1.35f,0x936f4e,0xc3a27d},
    {"Dacelo novaeguineae","Laughing Kookaburra",Form::kingfisher,.59f,.49f,.46f,1.07f,2.15f,0x817965,0xe5dbc3},
    {"Ara ararauna","Blue-and-yellow Macaw",Form::parrot,.58f,1.13f,.34f,1.37f,1.84f,0x4383a0,0xe6b354},
    {"Cacatua galerita","Sulphur-crested Cockatoo",Form::cockatoo,.57f,.49f,.28f,1.24f,2.12f,0xe3dfcd,0xf4ebcf},
    {"Cygnus olor","Mute Swan",Form::swan,.76f,.35f,.40f,1.82f,1.16f,0xdbdfd4,0xf1e6ce},
    {"Alcedo atthis","Common Kingfisher",Form::kingfisher,.45f,.24f,.42f,.88f,3.33f,0x367e92,0xca805b},
    {"Empidonax alnorum","Alder Flycatcher",Form::flycatcher,.46f,.47f,.23f,.98f,3.12f,0x7c8b75,0xd5d3ae},
    {"Anhinga anhinga","Anhinga",Form::darter,.64f,.77f,.53f,1.56f,1.56f,0x374950,0x59636a},
    {"Haliaeetus leucocephalus","Bald Eagle",Form::raptor,.71f,.55f,.34f,1.90f,.93f,0x655346,0xe7e1ca},
    {"Branta canadensis","Canada Goose",Form::goose,.73f,.32f,.34f,1.64f,1.47f,0x847967,0xccc1a3},
    {"Phalaenoptilus nuttallii","Common Poorwill",Form::nightjar,.49f,.49f,.11f,1.11f,2.68f,0x837b6c,0xb5a68f},
    {"Charadrius vociferus","Killdeer",Form::lapwing,.47f,.46f,.19f,1.12f,2.79f,0x9e917b,0xe6e0cb},
    {"Pandion haliaetus","Osprey",Form::raptor,.61f,.53f,.28f,1.72f,1.24f,0x695f53,0xe5e0d0},
    {"Antigone canadensis","Sandhill Crane",Form::crane,.70f,.29f,.46f,1.77f,1.01f,0x97988b,0xb8b7a7},
    {"Strix occidentalis","Spotted Owl",Form::owl,.61f,.43f,.16f,1.38f,1.82f,0x837466,0xaa9782},
    {"Pterodroma sandwichensis","Hawaiian Petrel",Form::petrel,.52f,.44f,.22f,1.54f,1.69f,0x566475,0xdddccf},
};
 
inline const Profile* findProfile(std::string_view scientific, std::string_view common) {
    for (const auto& p : profiles)
        if (scientific == p.scientific || (scientific.empty() && common == p.common))
            return &p;
    return nullptr;
}
} // namespace birds3d

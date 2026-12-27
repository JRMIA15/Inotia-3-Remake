#pragma once

// Original 13 px menu glyphs. Rows of equal colour are submitted as a single quad.
namespace inotia3::native::phone_art {
enum Glyph { Bag, Spark, Shield, Scroll, Party, Globe, Tome, Gear, Sword, Help, Gate, Scale, Save, Trash, Close, Reload, Eye, Audio };
inline constexpr const char* glyphs[][13] = {
    { "....kkkkk....","...khgggbk...","..kkbkkkbkk..",".kgghhhhggbk.","kgbbbbbbbbbbk",
      "kggrrrrrrrrbk","kbbbbgggbbbbk","khggkgwgkggbk","kbrbkgggkbrbk","kbrbbkkkbbrbk",
      "kbrbbbbbbbrbk",".kggbbbbbbbk.","..kkkkkkkkk.." },
    { "......k......",".....kwk..h..","..h..kwk.....","....ktwtk....","...kttwttk...",
      ".kkttwwwttkk.","kwwwwwhwwwwwk",".kkttwwwttkk.","...kttwttk...","....ktwtk....",
      ".....kwk..h..","..h..kwk.....","......k......" },
    { ".....kkk.....","...kkghgkk...",".kkghwwwggkk.","khgbbkkkbbggk","kgbttkwkttbgk",
      "kgbtwwwtttbgk","kgbtnkwkntbgk",".kbtnkwkntbk.",".kgbtnwntbgk.","..kgbtnnbgk..",
      "...kgbbbgk...","....kgggk....",".....kkk....." },
    { ".kkkkkkkkkk..","khhhhhhhhggk.","kgkhhhhhhkgk.","kkkhbbbbbkkk.","..khhhhhhgk..",
      "..khbbbbhgk..","..khhhhhhgk..","..khbbbhhgk..","..khhhrrhgk..",".kkgggrrgkk..",
      "khhhhhggggbk.","kgggggggbbbk.",".kkkkkkkkkk.." },
    { ".....kkk.....","....kghgk....","....khhgk....",".kk.kggbk.kk.","khhk.kkk.khhk",
      "kggkkrrrkkggk",".kkrhrrrbkkk.","kttkrgrrktttk","ktnkrrrrkntnk","knnkbbbbknnnk",
      ".kkkkkkkkkkk.",".............","............." },
    { "....kkkkk....","..kkhhhggkk..",".kgtwttggtgk.",".khgggttttbk.","khtgggtttttgk",
      "khtggtttgttgk","kgtttttgggtgk","kgtggttgggtbk","kgtgggttggnbk",".kbnggnnnnbk.",
      ".kgbnnbbbbgk.","..kkgggggkk..","....kkkkk...." },
    { "..kkkkkkkkk..",".khhhhhhhhbk.","kggggggggggk.","kgbrrrrrrrbk.","kgbrrrhrrrbk.",
      "kgbrrhghrrbk.","kgbrrrhrrrbk.","kgbrrrrrrrbk.","kgbrrrrrrrbk.","kgggggggggbk.",
      "khwwwwhhhhgk.",".kggggrrgggk.","..kkkkrkkkk.." },
    { ".....kkk.....","..k..khk..k..",".khkkghgkkhk.","..kghhhhgkk..","..khgkkkggk..",
      "kkghktttkggkk","khghktntkgggk","kkggktttkgbkk","..kggkkkgbk..","..khgggggbk..",
      ".khkkgbgkkgk.","..k..kgk..k..",".....kkk....." },
    { "..........kkk",".........kwhk","........kwhtk",".......kwhtk.","......kwhtk..",
      "..kk.kwhtk...","..kgkwhtk....","...kggtk.....","....khgk.....","...kbkkgk....",
      "..kbk..kk....",".kgk.........",".kk.........." },
    { "....kkkkk....","..kkhhhhgkk..",".khhgggggggk.",".khgkkkkkggk.",".kkk...khggk.",
      "......khggk..",".....khggk...",".....kgkk....",".....kkk.....",".............",
      ".....khk.....",".....kgk.....","......k......" },
    { "....kkkkk....","...kghhhgk...","..kghgggggk..",".kggbkkkbbgk.",".khbknntkbgk.",
      ".kgbknntkbgk.",".kgbknntkbgk.",".kgbknhgkbgk.",".kgbknntkbgk.",".kgbknntkbgk.",
      ".kggbbbbgggk.","khhhhhhhhhggk","kkkkkkkkkkkkk" },
    { ".kkkkkkkkkkk.", ".khhhhhhhhgk.", ".khgggggggbk.", ".kkkkkkkkkkk.", ".............", ".kkkkk.kkkkk.", ".kttnk.kttnk.", ".knnnk.knnnk.", ".kkkkk.kkkkk.", ".............", ".kkk.kkk.kkk.", ".khk.khk.khk.", ".kkk.kkk.kkk." },
    { ".kkkkkkkkkk..", "kggkwwwwwkgk.", "kgkknnnwwkhgk", "kgkknnnwwkhgk", "kgkkkkkkkkhgk", "kgggggggggggk", "kbbkkkkkkkbbk", "kbkhhhhhhkhbk", "kbkhbbbbhkhbk", "kbkhhhhhhhkbk", "kbkhbbbbhhkbk", "kbbkkkkkkkbbk", ".kkkkkkkkkkk." },
    { "....kkkkk....", "....khghk....", ".kkkkkkkkkkk.", "khhhhhhhhhhgk", ".kkkkkkkkkkk.", "..krhrrrhrk..", "..krbrrrbrk..", "..krbrrrbrk..", "..krbrrrbrk..", "..krbrrrbrk..", "..krrrrrrrk..", "...kbbbbbk...", "....kkkkk...." },
    { ".............", "..kk.....kk..", ".khhk...khhk.", ".kghhk.khhgk.", "..kghhkhhgk..", "...kghhhgk...", "....kghgk....", "...khhhhgk...", "..khhgkhhgk..", ".khhgk.khhgk.", ".kggk...kggk.", "..kk.....kk..", "............." },
    { ".....kkkk....", "...kkhhhgkk..", "..khggkkhgkk.", ".khgkk..kggk.", ".kgk...kkggkk", ".kk....kggggk", "........kkkk.", "..kkkk.......", ".kttttk...kk.", "..kttk...ktk.", "...kttkkttk..", "....knntnk...", ".....kkkk...." },
    { ".............", ".............", "....kkkkk....", "..kkghhhgkk..", ".khwkkkkkwhk.", "khwktwwtnkwhk", "kgwktwtnnkwgk", "kbwknnnnnkwbk", ".kgwkkkkkwgk.", "..kkgggggkk..", "....kkkkk....", ".............", "............." },
    { ".............","......kk.....",".....khk..k..","....khgk...k.","..kkhggk.k..k",
      ".khhwggk..k.k",".khhwggk..k.k",".kgghbgk..k.k","..kkhbgk.k..k","....khbk...k.",
      ".....khk..k..","......kk.....","............." }
};

template<class Draw>
void glyph(Glyph id, Draw draw) {
    for (int y=0;y<13;++y) {
        const char* line=glyphs[id][y];
        for(int x=0;x<13;) {
            const char c=line[x];
            const int first=x++;
            while(x<13 && line[x]==c) ++x;
            if (c=='.') continue;
            unsigned rgb=0x201115;
            switch(c) {
                case 'h': rgb=0xffdf8c; break;
                case 'w': rgb=0xfff6d5; break;
                case 'g': rgb=0xd89941; break;
                case 'b': rgb=0x80412a; break;
                case 'r': rgb=0xc54d31; break;
                case 't': rgb=0x61cbbe; break;
                case 'n': rgb=0x27606c; break;
            }
            draw(first,y,x-first,rgb);
        }
    }
}
} // namespace inotia3::native::phone_art

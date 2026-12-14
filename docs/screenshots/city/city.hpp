// Night skyline for the Partner G. Generates SCN2674 text and glyph RAM only.
#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <cstdlib>
#include <utility>

namespace city {
constexpr int cols = 132, rows = 24, width = cols * 4, height = rows * 12;
constexpr int period = 768, ground = 252;
static_assert(64 + cols * rows <= 4096);

enum Tone : uint8_t { black, dim, green, light };
struct Scene {
    Tone pixels[height][width]{};
    bool foreground[rows][cols]{};

    void box(int x, int y, int w, int h, Tone ink) {
        int left = std::max(x, 0), right = std::min(x + w, width);
        if (left >= right) return;
        for (int j = std::max(y, 0); j < std::min(y + h, height); ++j)
            std::fill(pixels[j] + left, pixels[j] + right, ink);
    }

    void dot(int x, int y, Tone ink) {
        if (unsigned(x) < width && unsigned(y) < height) pixels[y][x] = ink;
    }

    void sky() {
        // A fixed moon and sparse stars give the moving layers a reference.
        for (unsigned i = 1; i <= 72; ++i) {
            int x = 4*((i*2654435761u >> 12) % cols)+1;
            int y = 12*((i*i*373587883u >> 18) % 10) + (i%2?4:8);
            if (i % 7 == 0) {
                box(x-1, y, 3, 1, green);
                box(x, y-2, 1, 5, green);
            } else dot(x, y, green);
        }
        for (int y = -22; y <= 22; ++y)
            for (int x = -22; x <= 22; ++x)
                if (x*x + y*y <= 22*22 && (x-10)*(x-10) + (y+7)*(y+7) > 20*20)
                    dot(145+x, 34+y, light);
    }

    void cloud(int x, int base, int size) {
        // Rounded banks with a lit rim, shaded undersides and thin tails.
        for (int u = 0; u < size; ++u) {
            int top = 0;
            for (auto [center, r] : std::array<std::pair<int,int>, 5>{
                     {{12, 9}, {32, 13}, {55, 17}, {78, 11}, {93, 6}}}) {
                int dx = u * 100 / size - center;
                for (int v = 0; v*v + dx*dx <= r*r; ++v)
                    top = std::max(top, (v + r/2 + 2) * size / 100);
            }
            top = (top / 2) * 2;
            for (int y = 0; y < top; ++y) {
                bool rim = y >= top-2 || y==0;
                bool shade = y>=top-6 && (u+y)%2==0;
                Tone c = rim || shade ? green : black;
                dot(x+u, base-y, c);
            }
        }
        box(x-6,base,size+9,1,green);
        box(x+size/5,base-5,size/4,1,green);
        box(x+size/2,base-9,size/6,1,green);
        box(x+size-9,base-4,21,1,dim);
        box(x+8,base+4,size/3,1,dim);
    }

    void farCity(int left) {
        for (int i = 0; i < 32; ++i) {
            int x = left + i*18;
            int y = 120 + 12*((5*i + i/4 + i/9) % 7);
            box(x, y, 18, ground-y, dim);
            if (i%3) box(x+4, y-6, 10, 6, dim);
            if (i%4==2) box(x+8,y-18,1,14,dim);
            for (int j=y+4; j<ground; j+=6)
                for (int k=3;k<17;k+=4)
                    if ((j/6+k+i)%3) box(x+k,j,2,2,black);
        }
    }

    void building(int x, int y, int w, int style) {
        auto block = [&](int a,int b,int span,int h) {
            box(a,b,span,h,black);
            box(a+1,b+1,span-2,1,green);
            box(a+1,b+2,1,h-2,green);
            box(a+span-2,b+2,1,h-2,dim);
        };
        const int mid = x+w/2;
        if (style == 0) {
            // Stepped crown, mast and beacon.
            box(mid-1,y-45,3,26,black);
            box(mid,y-42,1,25,green);
            box(mid-1,y-46,3,3,light);
            block(mid-4,y-29,9,16);
            block(mid-8,y-18,17,14);
            block(x+4,y-9,w-8,12);
            for (int i=-4;i<=4;i+=4) box(mid+i,y-15,1,7,green);
        } else if (style == 1) {
            block(x+4,y-8,w/2,10);
            box(x+w-7,y-15,1,16,green);
            box(x+w-10,y-12,7,1,green);
        } else if (style == 2) {
            block(x+3,y-5,w-6,6);
            box(mid-1,y-12,3,8,dim);
        } else {
            // Rooftop tank on two supports.
            for (int j=0;j<5;++j) box(mid-2-j,y-23+j,5+2*j,1,green);
            box(mid-6,y-18,13,12,dim);
            box(mid-4,y-18,2,12,green);
            box(mid-6,y-10,13,1,black);
            for (int a : {-4,4}) box(mid+a,y-6,1,6,green);
        }
        block(x,y,w,ground-y);
        for (int j=y;j<ground;j+=12) {
            for (int u=4;u<w-3;u+=4) {
                if (style==0 && (u==4 || u==w-4)) {
                    box(x+u,j+3,1,10,green);
                    continue;
                }
                for (int v : {3,8}) {
                    int k = (u*13 + (j+v)*7 + u*j/4 + style*3) % 17;
                    if (k<3) continue;
                    box(x+u,j+v,style==2?3:2,style==1?2:3,green);
                }
            }
        }
    }

    void skyline(int t) {
        for (int origin = -(t*3/4); origin < width; origin+=576) farCity(origin);
        constexpr int roof[] = {168,192,132,180,204,156,108,192,168,144,204,180,
                                132,192,168,156,204,120,192,144,180,204,156,192};
        constexpr int type[] = {1,3,0,2,1,2,0,3,2,1,2,3,1,2,3,0,1,1,3,2,0,1,2,3};
        for (int origin = -t;origin<width;origin+=period)
            for (int i=0;i<24;++i)
                building(origin+32*i,roof[i],32,type[i]);
    }

    void pipe(int center, int lip, bool upper) {
        // Mirror the two ends vertically. A black keyline separates the
        // metal from the buildings even where their brightness matches.
        const int sign = upper?-1:1;
        const int length = upper ? lip+1 : ground-lip;
        for (int v=0;v<length;++v) {
            int y=lip+v*sign;
            int r=v<12?22:18;
            // Keep the complete tile boundary black behind the outline.
            int left = (center-r+4) & ~3;
            int right = (center+r-2) & ~3;
            for (int a=left; a<right; a+=4)
                if (unsigned(a)<width) foreground[y/12][a/4]=true;
            for(int u=-r;u<r;++u) {
                int i=u+r;
                Tone c=green;
                if (i<2 || i>=2*r-2 || v==0 || v==11 || v==12) c=black;
                else if (i>=6 && i<10) c=light;
                else if (i==4 || i==5 || i==10 || i==11) c=black;
                else if (i>=2*r-8 && i<2*r-4) c=dim;
                else if (i>=2*r-10 && i<2*r-8) c=black;
                else if (i>=2*r-4) c=black;
                else if (i>=2*r-14 && i<2*r-10) c=(i+y)%2?green:black;
                if (v==9 || v==13) c=black;
                if (v==10 && i>=2 && i<2*r-4) c=dim;
                if (v>=4 && v<=6 && (i==14 || i==15 || i==26 || i==27)) c=black;
                dot(center+u,y,c);
            }
        }
    }

    void sand(int t) {
        box(0,ground,width,height-ground,black);
        box(0,ground+1,width,2,light);
        box(0,ground+10,width,1,green);
        for(int x=0;x<width;++x) {
            int u=x+t*3;
            for(int j=3;j<10;++j)
                if ((u+j)%12<6) dot(x,ground+j,green);
            for(int j=12;j<36;++j) {
                // Broken, staggered grains and a shallow ripple under the lip.
                int q = (u+3*j)%32;
                bool grit = (j%12==3 && (q==1 || q==2 || q==25)) ||
                            (j%12==8 && (q==5 || q==17 || q==18 || q==19));
                bool shade = j<15+std::abs(8-(u%16))/2 && ((u+j)&1);
                if (!grit && !shade) dot(x,ground+j,dim);
            }
        }
    }

    explicit Scene(int t) {
        sky();
        for(int x=-t/2;x<width;x+=384) {
            cloud(x+10,59,86);
            cloud(x+128,95,103);
            cloud(x+242,47,64);
            cloud(x+289,119,76);
        }
        skyline(t);
        constexpr int ends[]={72,108,48,84,60,120,72,36,96,60};
        for (int origin=-2*t;origin<width;origin+=2*period)
            for (int i=0;i<10;++i) {
                int x=origin+48+4*(i*384/10);
                if(x<-22 || x>=width+22) continue;
                pipe(x,ends[i]-1,true);
                pipe(x,ends[i]+96,false);
            }
        sand(t);
    }
};

// A single character can have one phosphor level on black. Inverse
// video supplies the dim green level. Pack four stretched dots per line.
using Mask = std::uint64_t;
constexpr Mask full=(Mask(1)<<48)-1;
struct Screen {
    std::array<uint8_t,2048> glyphs{};
    std::array<uint8_t,cols*rows> codes{}, attrs{};
    struct Tile {
        int count=0, distance=49;
        bool exact=false;
        uint8_t code=0;
    };

    explicit Screen(const Scene &s) {
        std::map<Mask,Tile> tiles;
        std::array<Tile*,cols*rows> cells{};
        for(int cy=0;cy<rows;++cy) for(int cx=0;cx<cols;++cx) {
            int cell = cy*cols+cx;
            Mask bits=0;
            int dark=0, bright=0, count=0;
            for(int y=0;y<12;++y) for(int x=0;x<4;++x) {
                Tone tone = s.pixels[cy*12+y][cx*4+x];
                if(tone==black) continue;
                bits |= Mask(1) << (y*4+x);
                dark += tone==dim;
                bright += tone==light;
                ++count;
            }
            int level = bright ? light : dark*3>count ? dim : green;
            attrs[cell]=level==dim?0x24:level==green?0x04:0x14;
            auto &tile=tiles[level==dim ? full^bits : bits];
            ++tile.count;
            if(s.foreground[cy][cx]) tile.exact=true;
            if (cy<10 && (bright || bits==(Mask(1)<<17) || bits==(Mask(1)<<33) ||
                          bits==(Mask(0x22722)<<8) || bits==(Mask(0x22722)<<24))) tile.count+=80;
            cells[cell]=&tile;
        }

        // Spend scarce UDG slots where they correct the most visible dots.
        for(int g=0;g<128;++g) {
            int best=0;
            Mask pattern=0;
            for(auto &[bits,tile] : tiles) {
                int cost=tile.exact && tile.distance ? 100000000 : tile.distance*tile.distance*tile.count;
                if(cost>best) {best=cost; pattern=bits;}
            }
            if(!best) break;
            for(int y=0;y<12;++y) for(int x=0;x<4;++x)
                if((pattern>>(4*y+x))&1) glyphs[g*16+y]|=1<<(2*x);
            for(auto &[bits,tile]:tiles) {
                int cost=std::popcount(pattern^bits);
                if(cost<tile.distance) {tile.distance=cost;tile.code=g;}
            }
        }
        for(int i=0;i<cols*rows;++i) {
            if (cells[i]->exact && cells[i]->distance) throw std::runtime_error("UDG overflow");
            codes[i]=cells[i]->code;
        }
    }
};
} // namespace city

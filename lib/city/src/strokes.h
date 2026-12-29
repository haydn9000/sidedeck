#pragma once
// Letters as bent glass tubes: lines through points on a grid 4 wide and 6 high, "xyxyxy/xyxy".
namespace city {
inline const char* strokes(char c)
{
    switch (c) {
        case 'A': return "0602204246/0444";
        case 'B': return "00063645443303/3342413000";
        case 'C': return "4130100105163645";
        case 'D': return "00062644422000";
        case 'E': return "40000646/0333";
        case 'F': return "400006/0333";
        case 'G': return "41301001051636454323";
        case 'H': return "0006/4046/0343";
        case 'I': return "2026";
        case 'J': return "4045361605";
        case 'K': return "0006/400346";
        case 'L': return "000646";
        case 'M': return "0600234046";
        case 'N': return "06004640";
        case 'O': case '0': return "103041453616050110";
        case 'P': return "06003041423303";
        case 'Q': return "103041453616050110/3446";
        case 'R': return "06003041423303/2346";
        case 'S': return "413010010213334445361605";
        case 'T': return "0040/2026";
        case 'U': return "000516364540";
        case 'V': return "002640";
        case 'W': return "0016233640";
        case 'X': return "0046/4006";
        case 'Y': return "002340/2326";
        case 'Z': return "00400646";
        case '1': return "112026";
        case '2': return "01103041420646";
        case '3': return "0110304142331333444536160 5";
        case '4': return "36300444";
        case '5': return "4000033344453616 05";
        case '6': return "30100105163645443303";
        case '7': return "004016";
        case '8': return "103041423313020110/1304051636454433";
        case '9': return "1636454130100102133343";
        case ':': return "2122/2425";
        case '!': return "2023/2526";
        case '-': return "1333";
        case '/': return "0640";
        case '.': return "2526";
        // Katakana, for the signs: lower case letters stand for them
        case 'r': return "1030/02423416";            // ra
        case 'l': return "2026";                     // the long vowel, written downwards
        case 'm': return "3006/1245";                // me
        case 'n': return "0112/063541";              // n
        case 'b': return "1206/3246/3031/4041";      // ba
        case 'e': return "2021/024205/2326/3345";    // ne
        case 'o': return "0242/3036/3205";           // o
        case 's': return "0242/1014/303316";         // sa
        case 'i': return "4004/2326";                // i
        default: return "";
    }
}
}  // namespace city

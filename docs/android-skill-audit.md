# Audit skill Android

Pemeriksaan statis atas 96 skill dari game.dat dan kode port. Belum diuji di perangkat. Jarak memakai piksel dunia. Satu tile berukuran 16 piksel.

## Cara membaca hasil

- Tidak ada skill aktif yang mewajibkan pemain mengunci musuh terlebih dahulu. Saat memerlukan musuh, port memprioritaskan target yang masih valid lalu mencari musuh terdekat dalam jangkauan dan garis pandang. Jarak di tabel adalah batas pencarian awal.
- Tanpa target yang sesuai, cast dibatalkan sebelum MP atau cooldown terpakai. Proyektil yang sudah diluncurkan masih dapat terhalang atau kehilangan target. Efek area dan stun bisa memiliki perhitungan terpisah.
- MISS berasal dari roll akurasi. EVADE juga mencakup Perfect Evasion. Untuk fisik, nilai dasar miss adalah 1000 + rating pertahanan lawan dikurangi rating serang dan hit penyerang. Deadly Blow dan Strength Arrow menambah nilai ini untuk aksi tertentu di CHAR_Act_DD (0x7e28c). Teks skill asli mengklaim arah sebaliknya. Belum ada pengukuran frekuensi aktual.
- Kolom stat menghitung baris efek pratinjau dari T31, di luar biaya MP. Nilai menggambarkan efek per rank sebelum mitigasi lawan dan syarat pemicu. Efek pasif bersyarat belum semuanya diuji.

## Per kelas

### Barbarian

| ID | Skill | Sasaran | Jarak | Senjata wajib saat cast | Stat | Catatan |
|---|---|---|---|---|---|---|
| 14 | Raging Charge | Musuh | 140 | - | 2 |  |
| 15 | Blood-thirsty | Diri sendiri | - | - | 1 |  |
| 16 | Giant Strike | Area | 48 | - | 3 |  |
| 17 | Tear Armor | Musuh | 48 | - | 3 |  |
| 18 | Earthquake | Area | 128 | - | 2 |  |
| 19 | Fury Tornado | Diri sendiri | - | - | 2 |  |
| 20 | Tornado Whirlwind | Area | 64 | - | 2 | Flat damage mengikuti T26. |
| 21 | Berserk | Diri sendiri | - | - | 2 |  |
| 22 | Wild Instinct | Pasif | - | - | 2 |  |
| 23 | Strengthen Muscles | Pasif | - | - | 1 |  |
| 24 | Training | Pasif | - | - | 2 | MP mengikuti T26. |
| 25 | Weapon Expert | Pasif | - | - | 2 |  |
| 26 | Sharp Blade | Pasif | - | - | 1 |  |
| 27 | Iron Skin | Pasif | - | - | 2 |  |
| 28 | Revenge Incarnate | Pasif | - | - | 1 |  |
| 29 | Combat Instinct | Pasif | - | - | 1 |  |

### Templar

| ID | Skill | Sasaran | Jarak | Senjata wajib saat cast | Stat | Catatan |
|---|---|---|---|---|---|---|
| 30 | Touch of Light | HP relatif terendah | - | - | 2 |  |
| 31 | Justice Strike | Musuh | 48 | - | 3 |  |
| 32 | Justice Cry | Area | 160 | - | 2 |  |
| 33 | Holy Strike | Musuh | 48 | - | 3 |  |
| 34 | Holy Cry | Area | 128 | - | 3 |  |
| 35 | Barrier of Light | Party hidup | - | - | 2 |  |
| 36 | Wrath of Heaven | Musuh + area | 160 | - | 2 |  |
| 37 | Sword of Fury | Diri sendiri | - | - | 1 |  |
| 38 | Defense Skill | Pasif | - | - | 1 |  |
| 39 | Blade Enchantment | Pasif | - | - | 2 |  |
| 40 | Passion | Pasif | - | - | 2 |  |
| 41 | Weapon Specialization | Pasif | - | - | 3 |  |
| 42 | Holy Shield | Pasif | - | - | 1 |  |
| 43 | Shield Training | Pasif | - | - | 2 |  |
| 44 | Guardian Incarnate | Pasif | - | - | 1 |  |
| 45 | Holy Wrath | Pasif | - | - | 1 |  |

### Rogue

| ID | Skill | Sasaran | Jarak | Senjata wajib saat cast | Stat | Catatan |
|---|---|---|---|---|---|---|
| 46 | Hiding | Diri sendiri | - | - | 2 |  |
| 47 | Assassination | Musuh | 48 | - | 2 | Attr 57 ikut menambah miss saat Hiding. Attr 5 sementara tidak dibaca resolver. |
| 48 | Shadow Raid | Musuh | 160 | - | 3 |  |
| 49 | Poisoning | Musuh | 48 | - | 2 |  |
| 50 | Needle of Sleep | Area | 128 | - | 3 |  |
| 51 | Trick Attack | Musuh | 48 | - | 3 | Evasion mengikuti buff 16. |
| 52 | Lethal Poison | Musuh | 64 | - | 2 |  |
| 53 | Extreme Dodge | Diri sendiri | - | - | 2 |  |
| 54 | Swiftness | Pasif | - | - | 2 |  |
| 55 | Aggressiveness | Pasif | - | - | 2 |  |
| 56 | Efficient Combat | Pasif | - | - | 2 |  |
| 57 | Dual Weapon Specialization | Pasif | - | - | 1 |  |
| 58 | Killer's Vibe | Pasif | - | - | 1 |  |
| 59 | Sensible Dodge | Pasif | - | - | 1 |  |
| 60 | Deadly Blow | Pasif | - | - | 3 | Saat Hiding, tiap rank menambah 20 per mil ke miss Assassination. |
| 61 | Smoke Bomb | Pasif | - | - | 1 |  |

### Shadow Hunter

| ID | Skill | Sasaran | Jarak | Senjata wajib saat cast | Stat | Catatan |
|---|---|---|---|---|---|---|
| 62 | Multi Shot | Beberapa musuh | 180 | Bow / Crossbow | 2 | Dipengaruhi Strength Arrow. |
| 63 | Sniping | Diri sendiri | - | Bow / Crossbow | 1 |  |
| 64 | Ice Sniping | Musuh | 160 | Bow / Crossbow | 3 |  |
| 65 | Weakening Wedge | Musuh | 160 | Bow / Crossbow | 3 |  |
| 66 | Diversion | Musuh | 160 | - | 2 | State 11 diterapkan. Perubahan faksi belum terverifikasi. |
| 67 | Weakness Exposed | Party hidup | - | - | 1 |  |
| 68 | Arrow Shower | Musuh + area | 160 | Bow / Crossbow | 2 | Dipengaruhi Strength Arrow. Attr 5 sementara tidak dibaca resolver. |
| 69 | Group Hiding | Party hidup | - | - | 1 |  |
| 70 | Survival Skill | Pasif | - | - | 2 |  |
| 71 | Fatal Aiming | Pasif | - | - | 1 |  |
| 72 | Mana Arrow | Pasif | - | - | 1 |  |
| 73 | Long-Ranged Weapon Specialization | Pasif | - | - | 2 |  |
| 74 | Strength Arrow | Pasif | - | - | 2 | Menambah damage dan komponen miss sebesar (rank + 4) x 2 per mil. |
| 75 | Bull's Eye | Pasif | - | - | 2 |  |
| 76 | Concentration | Pasif | - | - | 1 |  |
| 77 | Darkness Shot | Pasif | - | - | 1 |  |

### Priest

| ID | Skill | Sasaran | Jarak | Senjata wajib saat cast | Stat | Catatan |
|---|---|---|---|---|---|---|
| 78 | Prayer of Light | Party hidup | - | - | 2 |  |
| 79 | Celestial Hammer | Musuh | 160 | - | 2 |  |
| 80 | True Vision | Diri sendiri | - | - | 1 | Buff 25 masih diterapkan ke caster saja. |
| 81 | Imbecility | Musuh | 160 | - | 3 |  |
| 82 | Solar Ray | Area | 160 | - | 3 |  |
| 83 | Darkness Blade | Party hidup | - | - | 1 |  |
| 84 | Holy Ground | Party hidup | - | - | 1 |  |
| 85 | Oblivion | Area | 160 | - | 1 |  |
| 86 | Light Affinity | Pasif | - | - | 2 |  |
| 87 | Holy Arrow | Pasif | - | - | 1 | Penggantian basic attack belum terverifikasi. |
| 88 | Meditation | Pasif | - | - | 1 |  |
| 89 | Reinforce Mana | Pasif | - | - | 1 |  |
| 90 | Fury of Light | Pasif | - | - | 1 |  |
| 91 | Protection of Light | Pasif | - | - | 2 |  |
| 92 | Benediction of Light | Pasif | - | - | 2 |  |
| 93 | Guardian Angel's Blessing | Pasif | - | - | 1 |  |

### Arch Mage

| ID | Skill | Sasaran | Jarak | Senjata wajib saat cast | Stat | Catatan |
|---|---|---|---|---|---|---|
| 94 | Fireball | Musuh + area | 160 | - | 3 |  |
| 95 | Summon Golem | Panggil golem | - | - | 3 | Durasi mengikuti runtime. Persentase HP dan ATK dari T31. |
| 96 | Call Lightning | Area | 192 | - | 2 | Kedua angka damage mengikuti T26. |
| 97 | Infuse Essence | Golem aktif | - | - | 3 |  |
| 98 | Cold Wave | Area | 160 | - | 2 | Flat damage mengikuti T26. |
| 99 | Missile Storm | Beberapa musuh | 180 | - | 3 |  |
| 100 | Foresight | Diri sendiri | - | - | 1 |  |
| 101 | Explode Golem | Golem aktif | - | - | 3 |  |
| 102 | Mage Armor | Pasif | - | - | 2 |  |
| 103 | Magic Arrow | Pasif | - | - | 1 | Penggantian basic attack belum terverifikasi. |
| 104 | Train | Pasif | - | - | 2 |  |
| 105 | Elemental Intensification | Pasif | - | - | 1 |  |
| 106 | Mana Blade | Pasif | - | - | 1 |  |
| 107 | Ethereal Form | Pasif | - | - | 1 | Perfect Evasion mengikuti buff 44. |
| 108 | Chaos Mana | Pasif | - | - | 1 |  |
| 109 | Golem Master | Pasif | - | - | 3 | Efek cooldown dan DEF belum sesuai dengan T31. |

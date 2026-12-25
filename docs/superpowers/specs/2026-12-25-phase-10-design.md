# Phase 10 — Desain UI dan perbaikan cutscene RG DS+

Draf untuk ditinjau sebelum implementasi. Acuan [laporan Phase 9C](../../../artifacts/pause/phase9c/laporan-phase-9c.md), [temuan pause](../../../artifacts/pause/phase9c/temuan-pause.md) dan [bukti Parker](../../../artifacts/pause/phase9c/temuan-story.md).

## Sasaran dan batas

Dekatkan susunan layar atas dengan port lama pada kondisi sebanding. Pertahankan manfaat kontrol layar bawah rebuild. Utamakan teks terbaca, identitas kelas, informasi yang akurat dan kesesuaian fokus dengan tombol yang benar-benar aktif. Dua pengecualian pilihan pengguna berlaku untuk seluruh pekerjaan.

- Percakapan karakter cutscene kembali memakai bubble modern. Narasi tanpa pembicara tetap di tengah. Pertahankan perilaku cerita, urutan pilihan dan dukungan bahasa dari Phase 8B.
- System mempertahankan tata letak dan opsi rebuild Phase 9A. Perbaiki hanya cacat visual yang terbukti. Tidak mengejar font, dekorasi atau mode tampilan port lama.

Prioritas perangkat adalah RG DS+ dua panel 1024×768. Kode inti dipakai bersama Android. Jaga kontrak input dan ruang tombol Android jika menyentuhnya. Tidak ada perluasan fitur Android, format save baru, perubahan statistik RPG atau pemasangan ke port produksi. Tidak menjalankan build, tes, SSH atau perubahan game saat merencanakan.

## Pilihan desain percakapan

Usulan awal memakai bubble dekat pembicara dengan portrait kecil jika tersedia. Ini memanfaatkan bingkai UI1 dan jalur NPC yang masih ada. Alternatif tanpa portrait memberi ruang lebih besar, tetapi pembicara lebih sulit dikenali ketika kamera bergerak. Alternatif bubble tetap di bawah lebih stabil namun dapat menutup aksi dan menghilangkan hubungan langsung dengan sprite. Pilihan detail ini masih bisa dikoreksi sebelum implementasi.

Nama berkontras di baris terpisah, teks rata kiri, latar cukup pekat di atas peta terang dan gelap. Sisakan area sendiri untuk penanda lanjut. Bubble mengikuti pembicara yang terlihat. Jika ruang di atas sempit, gunakan area bebas di tepi layar tanpa ekor yang menunjuk tokoh keliru. Jika aktor tidak ditemukan, pertahankan nama dan isi dialog. Pertahankan posisi dan ukuran sepanjang satu halaman saat huruf muncul. Kurangi perpindahan selama kamera bergerak. Nama panjang mendapat baris tambahan. Portrait boleh disembunyikan sebelum mengorbankan ruang teks. Jangan memotong isi atau mengecilkan huruf agar semua muat.

Teks dibagi menurut lebar aktual dan ruang untuk pilihan, bukan jumlah karakter tetap. Pelihara jeda eksplisit, penanda warna, kendali A untuk menuntaskan teks lalu maju, dan larangan Skip selama pilihan. Next menjadi aksi utama, Skip tetap sekunder. Dialog NPC biasa harus tetap dapat digunakan. Pelaksana memilih detail warna dan jarak akhir setelah memeriksa keterbacaan pada perangkat.

## Masalah cerita yang berdiri sendiri

Identifikasi perintah dialog Parker dari teks dan urutan event, lalu cari instans aktor yang seharusnya dipakai. Posisi awal di dekat semak dilaporkan salah. Jangan menjadikan posisi akhir di depan pintu sebagai koordinat awal tanpa bukti. Cari asal angka 3 yang muncul pada dua frame. Jaga angka damage sah, aktor lain dan kamera. Hilangnya angka saat dialog berikutnya belum membuktikan penyebabnya. Tidak ada perubahan HP bar, ekspresi atau portrait Parker tanpa bukti.

## Keputusan per layar

| Layar | Sasaran |
|---|---|
| Display | Ukur bidang gambar, rasio dan huruf pada mode rebuild saat ini sebelum memilih pembanding yang setara dengan Full Screen lama. Jangan paksa skala global atau ubah preferensi tersimpan. |
| Menu | Dekatkan ukuran logo dan posisi tombol dengan acuan. Cek fungsi OST & CREDIT. Gunakan hanya jika ada jalur yang berfungsi. Jika tidak, catat sebagai selisih fitur terpisah. |
| Role | Enam sprite kelas dapat dibedakan. Pertahankan identitas kelas pada deskripsi, preview dan pilihan. Cocokkan judul, karakter latar dan penyajian LUK dengan bukti. |
| Status | Kembalikan keterbacaan nilai dasar dan bonus. Pastikan AI Setting sesuai peran. |
| Equip | Perjelas tab, identitas kelas, nominal uang dan nama item lengkap saat dipilih. |
| Skill | Bingkai bulat, level terpisah dari gambar, pilihan yang sama di kedua layar, label sesuai pemetaan tombol. |
| Party | Pulihkan ringkasan atribut dan akses daftar 15 cadangan di atas. Pertahankan 3 anggota aktif serta 8+7 cadangan di bawah. Hindari tindakan kosong atau penghapusan tak sengaja. |
| Quest | Ikon dan penanda MAIN sesuai data. Objektif singkat tanpa pengulangan. Pertahankan Active dan Completed. |
| System | Pertahankan semua kontrol. Periksa batas teks, label status, tab fokus dan area tombol. Tidak ada perubahan jika tampilan lolos. |

## Bukti selesai

Gunakan adegan dan peran sebanding bila tersedia. Tandai kondisi yang belum teruji, termasuk Party penuh, dialog kanan dan pilihan panjang. Hanya minta pengambilan ulang untuk area yang terdampak. Tampilkan bukti per panel, hasil dan risiko tersisa. Hentikan pekerjaan implementasi sebelum compile untuk laporan dan persetujuan. Launcher uji memakai save terisolasi.

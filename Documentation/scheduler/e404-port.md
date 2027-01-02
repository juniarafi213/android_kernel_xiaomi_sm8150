# Port scheduler E404 untuk vayu

## Sumber

- Branch port: 17.0-e404-sched; kernel dasar 4.14.357.
- Dasar target: 3c2b199f5e67ac82fa9310e4ba541786e75ac251.
- Donor: deutereium/xiaomi_sm8150_kernel_e404, upstream staging,
  b554e8b6a3fce5ff46641c70989f892e57562d5b (30 Desember 2026).
- Referensi konfigurasi: arch/arm64/configs/vayu-bpf_defconfig donor.
  Konfigurasi schedulernya sama dengan vayu_defconfig donor.
- Sumber donor diekspor dari objek Git commit tersebut, bukan working tree
  kernel E404 lokal yang sudah dimodifikasi. Branch 17.0 tetap bersih.

Port mencakup scheduler, CPUFreq/schedutil, topology/capacity, FIE,
Energy Model, cpuset/UClamp assist, SchedTune dummy, serta kait FAS di
panel DSI dan retirement perintah KGSL. Pengaturan memori, root, filesystem,
charging, tegangan, dan profil DT/DTBO target tidak diganti dengan profil E404.

## Konfigurasi

Opsi disimpan di arch/arm64/configs/vendor/xiaomi/vayu.config agar urutan
fragment pada workflow build yang ada tetap dapat digunakan.

| Bagian | Nilai |
| --- | --- |
| Fair scheduler | EEVDF, implementasi dalam kernel/sched/fair.c |
| Pemilihan CPU | CASS |
| Pelacakan utilisasi | PELT, half-life 16 ms |
| Governor default | schedutil |
| Frequency invariance | FIE menggunakan PMU pada SM8150 |
| Thermal pressure | aktif; batas LMh dilaporkan ke FIE |
| Energy Model | aktif, tabel daya per inti SM8150AC dari donor |
| UClamp | task dan cgroup, 20 bucket, UClamp assist |
| Cpuset assist | audio/background/restricted/system-background 0-3; display 0-6; kamera/foreground/top-app 0-7 |
| FAS | aktif; boost Silver sesuai refresh rate, input dan retirement KGSL |
| SchedTune | antarmuka dummy untuk kompatibilitas userspace |
| Preemption/tick | PREEMPT, HZ=250, NO_HZ_IDLE, HRTICK |
| Group scheduling | CGROUP_SCHED aktif; FAIR_GROUP_SCHED, RT_GROUP_SCHED dan CFS_BANDWIDTH nonaktif |
| WALT/core_ctl | tidak digunakan |
| PSI | aktif untuk kompatibilitas lmkd ROM perangkat |
| CPU isolation | nonaktif, mengikuti donor |
| Scheduler debug/statistics | nonaktif, mengikuti konfigurasi efektif donor |
| Compiler mode | Clang ThinLTO, simbol target CONFIG_THINLTO |

PELT compatibility layer dan SchedTune dummy mempertahankan nama antarmuka
lama untuk userspace. Nilai node kompatibilitas WALT/SchedTune tidak berarti
algoritma WALT atau boost SchedTune lama sedang berjalan.

## Ketidakcocokan dan solusi

1. Defconfig lengkap donor dipetakan ke fragment vendor target. Simbol
   LTO_CLANG_THIN donor dipetakan ke LTO_CLANG=y dan THINLTO=y.
2. RCU dan swait dasar target dipertahankan. Layout RCU task_struct mengikuti
   implementasi target; deferred nocb wakeup ditangani saat rcu_idle_enter.
   Pemanggil housekeeping RCU memakai API baru dengan HK_FLAG_RCU.
3. Kait workqueue sleep/running, status sleeping worker, dan penghitungan
   worker aktif diselaraskan dengan scheduler donor.
4. Statistik bandwidth cgroup v2 memakai callback cftype target, bukan field
   css_extra_stat_show yang tidak tersedia. Snapshot monotonik cpuacct berada
   pada objek cpuacct. Urutan lock cpuset/hotplug target pada attach dipertahankan.
5. Tracepoint donor masih memakai util_est lama dan data WALT. Trace utilisasi
   disesuaikan dengan skalar PELT dan thermal pressure scheduler baru.
6. Inisialisasi generic scheduler clock diselaraskan dengan scheduler donor.
7. OSM target mempertahankan tabel frekuensi DT, OPP/tegangan dan manajemen
   clock. Ditambahkan registrasi FIE, pelaporan frekuensi, dan Energy Model.
   Profil effcpu khusus E404 tidak diimpor; tabel daya default donor dipakai.
8. Callback Energy Model donor memperlakukan frekuensi sebagai Hz, sedangkan
   API memakai kHz. Port memperbaiki satuannya. Tabel daya donor tetap perkiraan:
   rentang Silver lebih sempit daripada frekuensi hardware target. Validasi
   perangkat diperlukan sebelum menganggap model ini akurat.
9. API thermal CPU isolation lama hilang. Cooling menggunakan pembatasan
   frekuensi dan thermal pressure seperti donor. LMh dan proteksi sensor serta
   firmware target tetap aktif.
10. Toggle FAS donor bergantung pada driver profil board E404. Pada port ini
    /sys/kernel/e404/fas dipetakan ke /sys/module/fas/parameters/enabled,
    default Y. Driver profil baterai/DTBO/touchscreen tidak dibawa hanya untuk
    menyediakan toggle ini.
11. API matematika, IRQ work/SMP, rbtree, kthread stop/park, wait callback,
    dan alias prioritas RT diadaptasi. init_uclamp_rq tidak ditandai __init
    karena dipakai saat runtime. Buffer teks UClamp max diberi terminator.
12. Sisa cleanup cpumask lama pada donor dihapus setelah mekanisme isolasinya
    diganti dengan housekeeping; alokasi dan pelepasan mask harus berpasangan.
13. rbtree augmented mendukung callback lama tujuh argumen untuk mmap/driver
    target dan callback baru enam argumen untuk scheduler donor. Guard field
    memcg_kmem_skip_account mengikuti MEMCG dan !SLOB pada target.
14. Kapasitas CASS setelah thermal pressure dibatasi minimal satu agar pembagi
    tetap valid. Cooling CPU tidak memakai state frekuensi nol dari mekanisme
    isolasi lama.
15. Header cpumask target memakai nr_cpu_ids dinamis. Definisi, inisialisasi
    dan parameter boot nr_cpus pada kernel/smp.c mengikuti target, termasuk
    ketika NR_CPUS=8. Optimisasi konstanta donor tidak dipakai sebagian.
16. Penulisan scaling_min_freq/scaling_max_freq memakai jalur validasi policy
    CPUFreq target. Pembatasan donor yang mengabaikan penulisan minimum dan
    mengharuskan switch_mode thermal khusus untuk maksimum dihapus. Variabel
    switch_mode thermal target tetap privat; CPU cooling, LMh, serta validasi
    frekuensi driver tetap berlaku.

## Uji build melalui GitHub Actions

Uji kompilasi berikutnya dijalankan pada runner GitHub, bukan laptop lokal.
Workflow berada di repository juniarafi213/AnyKernel3-vayu-sm8150, branch
ci/e404-scheduler-tests, file .github/workflows/build-vayu.yml. Branch main
repository workflow dan branch kernel 17.0 tidak diubah.

Contoh menjalankan snapshot commit branch port menggunakan gh CLI:

    gh workflow run build-vayu.yml \
      --repo juniarafi213/AnyKernel3-vayu-sm8150 \
      --ref ci/e404-scheduler-tests \
      -f kernel_repo=juniarafi213/android_kernel_xiaomi_sm8150 \
      -f kernel_branch=COMMIT_SHA_YANG_SUDAH_DIPUSH \
      -f toolchain=aosp-clang-r563880c -f lto_mode=thin

Workflow memakai ubuntu-24.04, Clang r563880c pada commit
35ead62d26eca5ac9ad98ed6e879b2e89b697ac3, ThinLTO, dan tambahan swap 8 GiB.
Log, identitas source/toolchain, dan konfigurasi efektif disimpan sebagai
artifact diagnostik selama 14 hari, termasuk ketika kompilasi gagal.
Output Image/DTB/DTBO mentah hanya diunggah bila build berhasil. Sejak commit
workflow f5410ed, build berikutnya juga otomatis mengemas ZIP AnyKernel3 dan
SHA-256 sebagai artifact selama 30 hari. Opsi send_telegram (default aktif)
mengirim ZIP ke grup melalui bot apabila secrets TELEGRAM_BOT_TOKEN dan
TELEGRAM_CHAT_ID tersedia pada repository workflow; TELEGRAM_MESSAGE_THREAD_ID
opsional untuk topic grup. Panduan ada di ci/README.md repository workflow.
Tidak ada pembuatan release otomatis.

## Build

Dependensi: Clang/LLVM AArch64, make, bc, bison, flex, OpenSSL, libelf, dan
alat kompresi/device tree. Workflow yang sudah ada menyediakan AOSP Clang
r563880c. Argumen make lokal dengan LLVM pada PATH:

    make -j2 O=out ARCH=arm64 LLVM=1 LLVM_IAS=1 \
      CC='clang --target=aarch64-linux-gnu' HOSTCC=clang HOSTCXX=clang++ \
      LD=ld.lld AR=llvm-ar NM=llvm-nm OBJCOPY=llvm-objcopy \
      OBJDUMP=llvm-objdump READELF=llvm-readelf STRIP=llvm-strip \
      CROSS_COMPILE=aarch64-linux-gnu- CROSS_COMPILE_COMPAT=arm-linux-gnueabi- \
      vendor/sm8150-perf_defconfig vendor/debugfs.config \
      vendor/xiaomi/sm8150-common.config vendor/xiaomi/vayu.config

Build dengan argumen toolchain yang sama dan ganti target konfigurasi dengan:

    Image dtbs dtbo.img

Pada RAM kecil, gunakan ThinLTO dan batasi pekerjaan linker. Menonaktifkan
DEBUG_INFO pada konfigurasi output mengikuti workflow yang sudah ada dan
tidak mengganti algoritma scheduler.

## Status validasi

Build integrasi lokal dihentikan pada 2 Januari 2027 untuk memindahkan beban
kompilasi ke GitHub Actions. Percobaan 53252760472 gagal saat linking vmlinux
karena nr_cpu_ids dan switch_mode. Perbaikan pada poin 15-16 berada pada commit
279df6c14fa3cf1a6e1e063fbb914251d9a4370c.

Build Actions 53255154915 untuk commit tersebut BERHASIL pada 2 Januari 2027.
Job berjalan 11 menit 59 detik; linking vmlinux dan pembuatan Image selesai.
Artifact diagnostik memiliki errors.txt kosong. Audit konfigurasi efektif
menunjukkan 64 opsi scheduler cocok dengan donor dan ThinLTO aktif.

Output mentah telah diunduh ke
/home/jun/e404-scheduler-port/artifacts/actions-53255154915/.
Image berukuran 51.390.488 byte; header ARM64 valid. SHA-256 Image:

    3e0caaaf6184a07b3d138bd7c4178c965c49c97b5d6ad0794b7b388771fb9213

Empat DTB dasar, satu overlay vayu, dan dtbo.img juga tersedia; header serta
batas ukuran payload diperiksa dan checksum disimpan pada SHA256SUMS. dtbo.img
hasil make berisi 13 overlay; packaging khusus vayu harus membuat image DTBO
dari vayu-sm8150-overlay.dtbo seperti workflow packaging utama. Hasil build
ini telah dipaketkan menjadi ZIP AnyKernel3 di
/home/jun/e404-scheduler-port/packages/SM8150-vayu-E404-279df6c14fa3-test-20270102.zip.
ZIP lolos pemeriksaan CRC, checksum payload dan permission installer.

Log dan laporan validasi lokal:
/home/jun/e404-scheduler-port/audit/actions-53255154915/.
Boot pertama build berikutnya gagal; hasil pemeriksaan ada di bawah.
Stabilitas, thermal dan performa gaming belum dapat diuji.

### Perbaikan boot pertama

Build Actions 53259181066 berhasil menghasilkan ZIP AnyKernel3 untuk source
16e367aee1e33e4f2533633de0b1cec7df47595c dan mengirimkannya melalui Telegram.
Pengujian perangkat pada 2 Januari 2027 berhenti pada logo POCO.
console-ramoops-0 dari recovery mengonfirmasi kernel tersebut sempat
menjalankan init, lalu mengalami Oops pada 1,833340 detik:

    Unable to handle kernel paging request at virtual address 7fbea64078
    pc : kthread_is_per_cpu+0x10/0x30
    lr : load_balance+0xd90/0x17e0

Pemanggil baru dalam can_migrate_task() memeriksa semua task, sedangkan
kthread_is_per_cpu() target masih memakai to_kthread() lama yang menganggap
task pasti kernel thread. WARN_ON tidak menghentikan pembacaan set_child_tid;
pointer userspace kemudian dibaca sebagai struct kthread. Perbaikan
mengimpor __to_kthread() donor dan menggunakannya pada kthread_is_per_cpu()
agar task non-kthread dikembalikan sebagai NULL tanpa dereference pointer.

Warning terpisah pada topology_parse_cpu_capacity() disebabkan clk_put()
dipanggil untuk error pointer dari of_clk_get(). Pemanggilan clk_put() kini
berada di dalam pemeriksaan clock valid; fallback freq_factor tetap dipakai
ketika clock CPU tidak tersedia.

Reproducer host yang mengekstrak helper source mereproduksi SIGSEGV versi
lama dan lolos enam kasus klasifikasi dengan perbaikan, termasuk pointer
task userspace yang tidak dapat diakses. Ini bukan uji scheduler perangkat.
Perbaikan tetap membutuhkan build GitHub Actions dan uji boot ulang.
Log asli, patch diagnosis dan reproducer tersimpan lokal di
/home/jun/e404-scheduler-port/audit/boot-failure-20270102/.

### Kompatibilitas PSI dan statistik proc

Build perbaikan c855865963fbb7ca46a70bb8616718926ba5d08d berhasil pada
Actions 53263322033. Pada perangkat, kernel melewati crash sebelumnya dan
Android akhirnya melaporkan sys.boot_completed=1, tetapi layar tetap hitam
dengan ANR SystemUI, launcher dan layanan lain.

Logcat menunjukkan lmkd berulang kali keluar dengan pesan No kernel psi
monitor support dan Failed to initialize PSI monitors. /proc/pressure tidak
tersedia dan init.svc.lmkd terus restarting. CONFIG_PSI diaktifkan kembali
seperti konfigurasi dasar target, dengan PSI_DEFAULT_DISABLED nonaktif.
Ini penyimpangan yang diperlukan dari konfigurasi donor untuk mendukung
layanan ROM yang terpasang; bukan penggantian algoritma scheduler. PSI
per-cgroup tetap mengikuti opsi boot cgroup_disable=pressure yang ada,
sedangkan monitor global /proc/pressure tetap dapat digunakan.

Pemeriksaan juga menemukan /proc/loadavg mencetak jumlah task runnable
negatif sangat besar. API nr_running()/nr_iowait() kini mengembalikan
unsigned int, tetapi pemanggil proc lama masih memakai format long.
Format loadavg/stat disesuaikan menjadi unsigned int agar ABI teks proc
tetap benar. Nilai negatif itu sendiri bukan bukti counter runqueue rusak.

PSI yang hilang adalah kegagalan layanan yang terkonfirmasi. Belum terbukti
bahwa ini satu-satunya penyebab layar hitam atau ANR; build berikutnya
memerlukan pengujian boot dan pemeriksaan log lagi. Diagnostik tersimpan di
/home/jun/e404-scheduler-port/audit/bootanimation-20270102/.

## Pengujian perangkat

Perangkat vayu sudah terdeteksi melalui ADB recovery pada 2 Januari 2027.
Log boot gagal telah diamankan; perbaikan belum diuji boot di perangkat.
Setelah artefak perbaikan tersedia:

1. Simpan boot image yang diketahui berfungsi; catat ROM/firmware dan kernel
   pembanding. Pastikan mekanisme pemulihan perangkat tersedia sebelum flash.
2. Periksa boot, pstore/dmesg, watchdog, RCU stall, cgroup/cpuset, governor,
   FIE, Energy Model, batas frekuensi dan thermal pressure.
3. Uji refresh rate yang didukung, input, suspend/resume, deep sleep, audio,
   kamera, pengisian daya dan idle minimal 30 menit.
4. Samakan suhu awal, baterai, ROM, brightness, refresh rate, konektivitas dan
   aplikasi latar. Jalankan skenario game sama minimal tiga kali dengan jeda
   pendinginan. Bandingkan dengan kernel dasar yang diketahui berfungsi.
5. Catat median/p95/p99 frame time, stutter, suhu baterai/SoC, residency
   frekuensi, throttling dan konsumsi daya memakai metode yang sama.
6. Gunakan profil ori sebagai baseline. Uji FAS aktif/nonaktif satu per satu;
   hindari mengubah scheduler, thermal dan memori bersamaan. Profil daily dan
   gaming ditentukan dari pengujian perangkat, bukan keberhasilan build.

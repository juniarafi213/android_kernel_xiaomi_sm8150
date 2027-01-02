# KernelSU-Next UAPI 7 untuk vayu

Source: KernelSU-Next/KernelSU-Next, branch legacy, commit
aff55cb161b41be6668079b32db9b8609c7640fa (23 Desember 2026).
Kernel dan direktori uapi disalin ke KernelSU-Next/ dalam repository ini,
termasuk lisensi upstream. drivers/kernelsu mengarah ke kernel vendored;
checkout Actions tidak membutuhkan submodule atau unduhan source tambahan.

UAPI dilaporkan sebagai 7, termasuk UID policy snapshot dan event fd, bukan
sekadar mengubah angka versi. Versi driver dipin ke 33337, mengikuti rumus
upstream legacy: 30000 + 3048 commit + offset 289. Identitas source juga
disimpan dalam UPSTREAM.json.

## Integrasi

CONFIG_KSU=y dan CONFIG_KSU_MANUAL_HOOK=y pada fragment vayu. Manager
dan policy profiles aktif, debug nonaktif. Hook source meliputi execveat
(native/compat), faccessat, statx, read, fstat/fstat64, reboot dan input
untuk safe mode. Hook UID/SELinux didaftarkan melalui API LSM kernel.
Kernel thread yang mengeksekusi file tanpa filename tidak dilewatkan ke
hook execveat. Seluruh call site dipagari CONFIG_KSU_MANUAL_HOOK.

Metode syscall-table upstream memerlukan ABI syscall kernel 4.17 ke atas;
metode kprobes upstream menyarankan 5.10 ke atas. Kernel ini tetap memakai
hook manual tanpa mengaktifkan backend tersebut.

## Penyesuaian Linux 4.14

- Kbuild tidak boleh mengedit source kernel ketika dijalankan. Blok sed
  upstream dihapus. Accessor SELinux yang diperlukan sudah tersedia pada
  target. Backport path_umount diterapkan secara eksplisit di namespace.c
  dengan pemeriksaan hak, mount root, mount locked dan flags, serta
  pelepasan referensi path seperti upstream.
- Akses field seccomp.filter_count dibatasi pada kernel yang memilikinya;
  struktur seccomp target tidak diubah.
- Mode manual memakai integrasi init.rc upstream. Runner preinit tambahan
  dinonaktifkan untuk mode ini agar tidak bergantung pada ABI syscall
  pt_regs yang lebih baru atau keberadaan headers_install pada runner.
- Pemindaian packages.list pada hook LSM ditunda ke task_work agar
  tidak membuka file saat rename masih memegang lock direktori.
- Log su pada hook manual membedakan filename kernel dengan argv
  userspace, termasuk aplikasi 32-bit; argv tidak didereferensikan
  sebagai array pointer kernel. kvcalloc dan tipe __poll_t memakai
  backport target, tanpa mendefinisikan ulang tipe berdasarkan versi kernel.
- Dependensi SELinux dinyatakan dalam Kconfig. Tidak ada perubahan pada
  scheduler, governor, PSI, thermal atau konfigurasi performa.

## Manager dan pengujian

Gunakan KernelSU-Next Manager resmi bertanda tangan upstream yang
kompatibel UAPI 7; branch legacy upstream mencatat pengujian dengan
Manager v3.4.2. KernelSU Manager varian lain bukan pasangan yang sama.

Build menggunakan workflow AnyKernel3 yang sama, Clang r563880c dan
ThinLTO di GitHub Actions. ZIP mengandung kernel built-in; tidak perlu
memasang kernelsu.ko GKI pada perangkat 4.14 ini.

Validasi perangkat diperlukan setelah flash: boot normal, deteksi driver
dan UAPI pada Manager, setup daemon dan reboot jika diminta Manager,
persetujuan root per aplikasi, su -c id, modul, SELinux enforcing,
deep sleep dan stabilitas. Root tidak diberikan otomatis kepada shell.
Jangan memasang modul pada uji boot pertama supaya hasil integrasi
inti dapat diamati sendiri. Belum diuji di perangkat pada saat commit ini.

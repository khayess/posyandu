// SIPOS - Sistem Informasi Pengelolaan Posyandu (C++11), disesuaikan dengan SRS
// Kompilasi Linux (hosting): g++ -std=c++11 -O2 main.cpp -o sipos -lcrypt
// Linker Code::Blocks: tambahkan ws2_32
#ifdef _WIN32
#include <winsock2.h>
typedef int socklen_t;
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <crypt.h>
#include <csignal>
typedef int SOCKET;
#define closesocket close
#define INVALID_SOCKET -1
#endif
#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iostream>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>
using namespace std;

typedef vector<string> Baris;          // [0] = id, sisanya isi kolom
typedef map<string, string> Form;

string esc(const string& s) {
    string o;
    for (char c : s) {
        if (c == '<') o += "&lt;"; else if (c == '>') o += "&gt;";
        else if (c == '&') o += "&amp;"; else if (c == '"') o += "&quot;";
        else if (c == '\'') o += "&#39;";
        else o += c;
    }
    return o;
}
string kecil(string s) { transform(s.begin(), s.end(), s.begin(), ::tolower); return s; }
string waktu(const char* format) {      // selalu WIB (UTC+7), di server mana pun
    time_t t = time(0) + 7 * 3600; char b[32];
    strftime(b, sizeof b, format, gmtime(&t)); return b;
}
string env(const char* k) { const char* v = getenv(k); return v ? v : ""; }
string acak(int n) {
    static const char* a = "abcdefghjkmnpqrstuvwxyz23456789";
    random_device rd; string o;
    for (int i = 0; i < n; i++) o += a[rd() % 31];
    return o;
}
// Linux: bcrypt (sesuai SRS). Windows/Code::Blocks: hash sederhana, hanya untuk demo lokal.
string hashSandi(const string& s, const string& lama = "") {
#ifdef _WIN32
    unsigned long long h = 1469598103934665603ULL;
    for (unsigned char c : "sipos#" + s) { h ^= c; h *= 1099511628211ULL; }
    ostringstream o; o << hex << h; return o.str();
#else
    const char* garam = lama.empty() ? crypt_gensalt("$2b$", 10, 0, 0) : lama.c_str();
    const char* r = garam ? crypt(s.c_str(), garam) : 0;
    return r ? r : "!";
#endif
}
bool cocokSandi(const string& s, const string& h) { return hashSandi(s, h) == h; }

// tipe: text, user, hp, nik, pass, date, past (<= hari ini), dec (> 0), usia (>= 0),
//       minggu (1-45), tensi, note (boleh kosong), auto (diisi sistem), =a|b, @modul
struct Kolom { string label, tipe; };

class Modul {
public:
    string kunci, judul, peran;
    vector<Kolom> kolom;
    vector<Baris> data;
    Modul() {}
    Modul(string k, string j, string p, vector<Kolom> c) : kunci(k), judul(j), peran(p), kolom(c) { muat(); }
    void muat() {
        ifstream f(berkas().c_str());
        string l, x;
        while (getline(f, l)) {
            Baris b; istringstream s(l);
            while (getline(s, x, '\t')) b.push_back(x);
            b.resize(kolom.size() + 1);
            data.push_back(b);
        }
    }
    string berkas(const string& awalan = "v2_") const { return awalan + kunci + ".txt"; }
    void cadangkan() const {               // NFR-05: satu salinan per hari
        string tujuan = berkas("backup_" + waktu("%Y-%m-%d") + "_");
        if (ifstream(tujuan.c_str())) return;
        ifstream asal(berkas().c_str());
        if (asal) { ofstream o(tujuan.c_str()); o << asal.rdbuf(); }
    }
    void simpan() const {
        cadangkan();
        ofstream f(berkas().c_str());
        for (const Baris& b : data) {
            for (const string& x : b) f << x << '\t';
            f << '\n';
        }
    }
    Baris* cari(const string& id) {
        for (Baris& b : data) if (b[0] == id) return &b;
        return nullptr;
    }
};

class Aplikasi {
    map<string, Modul> m;
    vector<string> urut;
    struct Sesi { string id, user, level; time_t akhir; };
    map<string, Sesi> sesi;
    map<string, pair<int, time_t> > gagal;     // per username / NIK

    void tambah(const Modul& x) { m[x.kunci] = x; urut.push_back(x.kunci); }
    string nama(const string& mod, const string& id) {
        Baris* b = m[mod].cari(id);
        if (!b) return "-";
        const Kolom& k = m[mod].kolom[0];
        return k.tipe[0] == '@' ? nama(k.tipe.substr(1), (*b)[1]) + " (" + (*b)[3] + ")" : (*b)[1];
    }
    string tampil(const Kolom& k, const string& v) {
        if (k.tipe == "pass") return "••••••";
        if (k.tipe == "auto") return esc(nama("akun", v));
        return esc(k.tipe[0] == '@' ? nama(k.tipe.substr(1), v) : v);
    }
    string nilaiKolom(Modul& x, const Baris& b, const string& label) {
        for (size_t i = 0; i < x.kolom.size(); i++)
            if (x.kolom[i].label == label) return b[i + 1];
        return "";
    }
    // saring: baris yang ditampilkan (kosong = semua)
    string tabel(Modul& x, const string& cari, bool ubah, const vector<Baris>& baris) {
        string h = "<div class=wrap><table><tr>";
        for (const Kolom& k : x.kolom) h += "<th>" + k.label;
        if (ubah) h += "<th>Aksi";
        int n = 0;
        for (const Baris& b : baris) {
            string isi, teks;
            for (size_t i = 0; i < x.kolom.size(); i++) {
                string t = tampil(x.kolom[i], b[i + 1]);
                isi += "<td>" + t; teks += t + " ";
            }
            if (kecil(teks).find(kecil(esc(cari))) == string::npos) continue;
            h += "<tr>" + isi; n++;
            if (ubah) h += "<td><a href='/m?k=" + x.kunci + "&id=" + b[0] + "'>Ubah</a>";
        }
        h += "</table></div>";
        return n ? h : "<p class=mute>Belum ada data.</p>";
    }
    string formulir(Modul& x, const string& id) {
        Baris* lama = x.cari(id);
        string h = "<form method=post action='/m?k=" + x.kunci + "' class='card grid'><input type=hidden name=id value='" + (lama ? esc(id) : "") + "'>";
        for (size_t i = 0; i < x.kolom.size(); i++) {
            const Kolom& k = x.kolom[i];
            if (k.tipe == "auto") continue;
            string n = "f" + to_string(i), v = lama ? (*lama)[i + 1] : "";
            h += "<label>" + k.label;
            if (k.tipe[0] == '=' || k.tipe[0] == '@') {
                h += "<select name=" + n + " required><option value=''>Pilih...</option>";
                vector<pair<string, string> > op;
                if (k.tipe[0] == '@') {
                    string r = k.tipe.substr(1);
                    for (const Baris& b : m[r].data) op.push_back(make_pair(b[0], nama(r, b[0])));
                } else {
                    istringstream s(k.tipe.substr(1)); string o;
                    while (getline(s, o, '|')) op.push_back(make_pair(o, o));
                }
                for (auto& o : op) h += "<option value='" + esc(o.first) + "'" + (o.first == v ? " selected" : "") + ">" + esc(o.second) + "</option>";
                h += "</select>";
            } else {
                string t = k.tipe == "pass" ? "password" : (k.tipe == "date" || k.tipe == "past") ? "date"
                         : (k.tipe == "dec" || k.tipe == "usia" || k.tipe == "minggu") ? "number" : "text";
                h += "<input name=" + n + " type=" + t;
                if (t == "number") h += k.tipe == "dec" ? " step=0.01 min=0.01" : k.tipe == "usia" ? " step=1 min=0" : " step=1 min=1 max=45";
                if (k.tipe == "past") h += " max=" + waktu("%Y-%m-%d");
                if (k.tipe == "nik") h += " pattern='[0-9]{16}' title='16 digit angka'";
                if (k.tipe == "tensi") h += " placeholder='120/80'";
                if (k.tipe == "note") h += " maxlength=1000 value='" + esc(v) + "'>";
                else if (k.tipe == "pass") h += lama ? " placeholder='Kosongkan jika tetap'>" : " minlength=8 required>";
                else h += " value='" + esc(v) + "' required>";
            }
            h += "</label>";
        }
        return h + "<button>" + (lama ? "Simpan perubahan" : "Tambah data") + "</button></form>";
    }
    static bool angkaSaja(const string& v) { return !v.empty() && v.find_first_not_of("0123456789") == string::npos; }
    static bool tanggalSah(const string& v) {
        return v.size() == 10 && v[4] == '-' && v[7] == '-' && angkaSaja(v.substr(0, 4) + v.substr(5, 2) + v.substr(8))
            && v.substr(5, 2) >= "01" && v.substr(5, 2) <= "12" && v.substr(8) >= "01" && v.substr(8) <= "31";
    }
    string periksa(const Kolom& k, const string& v) {   // aturan kamus data SRS
        if (v.size() > (k.tipe == "note" ? 1000u : 255u)) return k.label + " terlalu panjang.";
        if (k.tipe == "note") return "";
        if (v.empty()) return k.label + " wajib diisi.";
        if (k.tipe == "nik" && (v.size() != 16 || !angkaSaja(v))) return "NIK harus 16 digit.";
        if (k.tipe == "hp" && (v.size() < 8 || v.size() > 15 || v.find_first_not_of("0123456789+") != string::npos)) return "No HP harus 8-15 digit.";
        if (k.tipe == "user" && (v.size() < 4 || v.size() > 50 || v.find(' ') != string::npos)) return "Username 4-50 karakter tanpa spasi.";
        if ((k.tipe == "date" || k.tipe == "past") && !tanggalSah(v)) return k.label + " tidak valid.";
        if (k.tipe == "past" && v > waktu("%Y-%m-%d")) return k.label + " tidak boleh melebihi hari ini.";
        if (k.tipe == "dec" || k.tipe == "usia" || k.tipe == "minggu") {
            char* sisa; double d = strtod(v.c_str(), &sisa);
            if (*sisa) return k.label + " harus berupa angka.";
            if (k.tipe == "dec" && !(d > 0 && d < 1000)) return k.label + " harus lebih dari 0.";
            if (k.tipe == "usia" && !(angkaSaja(v) && d <= 216)) return k.label + " harus bilangan bulat 0 atau lebih.";
            if (k.tipe == "minggu" && !(angkaSaja(v) && d >= 1 && d <= 45)) return "Usia hamil harus 1-45 minggu.";
        }
        if (k.tipe == "tensi") {
            size_t g = v.find('/');
            if (g == string::npos || !angkaSaja(v.substr(0, g)) || !angkaSaja(v.substr(g + 1))) return "Tekanan darah berformat sistolik/diastolik, mis. 120/80.";
        }
        if (k.tipe[0] == '=' && ("|" + k.tipe.substr(1) + "|").find("|" + v + "|") == string::npos) return "Pilihan " + k.label + " tidak dikenal.";
        if (k.tipe[0] == '@' && !m[k.tipe.substr(1)].cari(v)) return "Data rujukan tidak ditemukan.";
        return "";
    }
    void audit(const string& user, const string& aksi) {   // NFR-11
        ofstream f("audit.log", ios::app);
        f << waktu("%Y-%m-%d %H:%M:%S") << '\t' << user << '\t' << aksi << '\n';
    }
    string simpanData(Modul& x, Form& f, const Sesi& u) {
        Baris* lama = x.cari(f["id"]);
        Baris b(x.kolom.size() + 1);
        int maks = 0;
        for (const Baris& r : x.data) maks = max(maks, atoi(r[0].c_str()));
        b[0] = lama ? (*lama)[0] : to_string(maks + 1);
        for (size_t i = 0; i < x.kolom.size(); i++) {
            const Kolom& k = x.kolom[i];
            string v = k.tipe == "auto" ? (lama ? (*lama)[i + 1] : u.id) : f["f" + to_string(i)];
            for (char& c : v) if (c == '\t' || c == '\n' || c == '\r') c = ' ';
            if (k.tipe == "pass") {
                if (v.empty() && lama) v = (*lama)[i + 1];
                else if (v.size() < 8) return "Kata sandi minimal 8 karakter.";
                else v = hashSandi(v);
            } else if (k.tipe != "auto") {
                string salah = periksa(k, v);
                if (!salah.empty()) return salah;
            }
            if (k.tipe == "nik" || k.tipe == "user" || k.label == "Nama Imunisasi")
                for (const Baris& r : x.data)
                    if (r[0] != b[0] && kecil(r[i + 1]) == kecil(v)) return k.label + " sudah terdaftar.";
            b[i + 1] = v;
        }
        if (x.kunci == "posyandu")
            for (const Baris& r : x.data)
                if (r[0] != b[0] && kecil(r[1]) == kecil(b[1]) && kecil(r[3]) == kecil(b[3])) return "Posyandu dengan nama dan kelurahan ini sudah ada.";
        string jejak = (lama ? "ubah " : "tambah ") + x.kunci + " #" + b[0];
        if (lama) {                        // nilai sebelumnya dicatat (sandi tidak)
            jejak += " | sebelum:";
            for (size_t i = 0; i < x.kolom.size(); i++)
                if (x.kolom[i].tipe != "pass") jejak += " " + x.kolom[i].label + "=" + (*lama)[i + 1] + ";";
            *lama = b;
        } else x.data.push_back(b);
        x.simpan();
        audit(u.user, jejak);
        return "";
    }
    string laporan(const string& bln, const Sesi& u) {
        string h = "<h1>Laporan Bulanan</h1><form class='card grid noprint'><label>Bulan dan tahun<input type=month name=bulan required value='" + esc(bln) + "'></label><button>Tampilkan</button></form>";
        if (bln.size() != 7) return h;
        Baris* akun = m["akun"].cari(u.id);
        string pos = akun ? nama("posyandu", (*akun)[5]) : "-";
        h += "<div class=card><b>Posyandu:</b> " + esc(pos) + "<br><b>Periode:</b> " + esc(bln) + "<br><b>Dibuat:</b> " + waktu("%d-%m-%Y %H:%M") + " WIB<br><b>Pembuat:</b> " + esc(u.user) + "</div>";
        map<string, bool> giat;            // kegiatan milik posyandu ini pada periode terpilih
        vector<Baris> g;
        for (const Baris& b : m["giat"].data)
            if (b[2].compare(0, 7, bln) == 0 && akun && b[5] == (*akun)[5]) { giat[b[0]] = true; g.push_back(b); }
        h += "<h3>Kegiatan (" + to_string(g.size()) + ")</h3>" + tabel(m["giat"], "", false, g);
        string rekap, rinci;
        for (const char* k : {"cekbalita", "cekibu", "imun"}) {
            vector<Baris> d;
            for (const Baris& b : m[k].data) if (giat.count(nilaiKolom(m[k], b, "Kegiatan"))) d.push_back(b);
            rekap += "<div class=card><span class=big>" + to_string(d.size()) + "</span>" + m[k].judul + "</div>";
            rinci += "<h3>" + m[k].judul + "</h3>" + tabel(m[k], "", false, d);
            if (string(k) == "imun") {
                map<string, int> per;
                for (const Baris& b : d) per[nama("jenis", nilaiKolom(m[k], b, "Jenis"))]++;
                rinci += "<h3>Rekap per jenis imunisasi</h3><div class=card>";
                for (auto& p : per) rinci += esc(p.first) + ": <b>" + to_string(p.second) + "</b><br>";
                rinci += per.empty() ? "Belum ada data.</div>" : "</div>";
            }
        }
        return h + "<div class=grid>" + rekap + "</div>" + rinci + "<button class=noprint onclick='print()'>Cetak laporan</button>";
    }
    string halaman(const string& isi, const string& level) {
        string nav;
        if (!level.empty()) {
            nav = "<nav><b>✚ SIPOS</b><a href=/>Beranda</a>";
            for (const string& k : urut)
                if (m[k].peran == level) nav += "<a href='/m?k=" + k + "'>" + m[k].judul + "</a>";
            if (level == "Puskesmas") nav += "<a href=/laporan>Laporan Bulanan</a>";
            nav += "<a href=/logout>Keluar (" + level + ")</a></nav>";
        }
        return "<!doctype html><html lang=id><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>SIPOS</title><style>"
        "*{box-sizing:border-box}body{margin:0;font:15px 'Segoe UI',sans-serif;background:#f3f7f6;color:#1f2d2b}"
        "nav{display:flex;flex-wrap:wrap;gap:6px;padding:14px 5%;background:linear-gradient(120deg,#0f766e,#14b8a6)}nav b{color:#fff;font-size:20px;margin-right:auto}"
        "nav a{color:#fff;text-decoration:none;padding:6px 12px;border-radius:20px}nav a:hover{background:#ffffff30}"
        "main{max-width:1000px;margin:28px auto;padding:0 18px}h1{font-weight:600;color:#0f766e}"
        ".card{background:#fff;padding:22px;border-radius:16px;box-shadow:0 8px 30px #0f766e18;margin-bottom:20px}"
        ".grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(210px,1fr));gap:14px;align-items:end}"
        "input,select{display:block;width:100%;margin-top:5px;padding:10px;border:1px solid #cfe0dd;border-radius:10px;font:inherit}"
        "button{padding:11px;border:0;border-radius:10px;background:#0f766e;color:#fff;font-weight:600;cursor:pointer}"
        ".wrap{overflow:auto;border-radius:14px;background:#fff;margin:12px 0}table{width:100%;border-collapse:collapse}"
        "th,td{padding:12px;text-align:left;border-bottom:1px solid #e6efed}th{background:#e6f4f1}a{color:#0f766e}"
        ".err{background:#fee2e2;color:#991b1b;padding:12px;border-radius:10px}.mute{color:#6b7f7c}.big{font-size:34px;color:#0f766e;display:block}"
        ".login{max-width:390px;margin:6vh auto}.login .grid{grid-template-columns:1fr}@media print{nav,.noprint{display:none}}</style>" + nav + "<main>" + isi + "</main></html>";
    }
    string login(const string& pesan) {
        return "<div class=login><h1>✚ SIPOS</h1><p class=mute>Sistem Informasi Pengelolaan Posyandu</p>" + pesan +
            "<form method=post action=/login class='card grid'><label>Username<input name=u required></label>"
            "<label>Kata sandi<input name=p type=password required></label><button>Masuk</button></form>"
            "<a href=/info>Informasi untuk Orang Tua →</a></div>";
    }
    bool terkunci(const string& k) { return gagal.count(k) && time(0) < gagal[k].second; }
    void catatGagal(const string& k) {     // NFR-10: 5 kali gagal = jeda 1 menit
        if (gagal.size() > 1000) gagal.clear();
        if (++gagal[k].first >= 5) gagal[k] = make_pair(0, time(0) + 60);
    }

public:
    Aplikasi() {
        tambah(Modul("akun", "Akun", "Admin", {{"Nama Lengkap","text"},{"Username","user"},{"Kata Sandi","pass"},{"Level","=Admin|Kader|Bidan|Puskesmas"},{"Posyandu","@posyandu"}}));
        tambah(Modul("posyandu", "Posyandu", "Admin", {{"Nama Posyandu","text"},{"Alamat","text"},{"Kelurahan","text"}}));
        tambah(Modul("jenis", "Jenis Imunisasi", "Admin", {{"Nama Imunisasi","text"},{"Usia Anjuran (bulan)","usia"}}));
        tambah(Modul("ortu", "Orang Tua", "Kader", {{"Nama Ibu","text"},{"NIK Ibu","nik"},{"Nama Ayah","text"},{"No HP","hp"},{"Posyandu","@posyandu"}}));
        tambah(Modul("balita", "Balita", "Kader", {{"Nama Balita","text"},{"Tanggal Lahir","past"},{"Jenis Kelamin","=L|P"},{"Orang Tua","@ortu"}}));
        tambah(Modul("ibu", "Ibu Hamil", "Kader", {{"Nama","text"},{"NIK","nik"},{"Tanggal Lahir","past"},{"HPHT","past"},{"Posyandu","@posyandu"}}));
        tambah(Modul("giat", "Kegiatan", "Kader", {{"Nama Kegiatan","text"},{"Tanggal","date"},{"Lokasi","text"},{"Status","=terjadwal|selesai|batal"},{"Posyandu","@posyandu"},{"Penanggung Jawab","auto"}}));
        tambah(Modul("cekbalita", "Periksa Balita", "Kader", {{"Kegiatan","@giat"},{"Balita","@balita"},{"Berat (kg)","dec"},{"Tinggi (cm)","dec"},{"Status Gizi","text"},{"Catatan","note"}}));
        tambah(Modul("cekibu", "Periksa Ibu Hamil", "Bidan", {{"Kegiatan","@giat"},{"Ibu Hamil","@ibu"},{"Usia Hamil (minggu)","minggu"},{"Berat (kg)","dec"},{"Tekanan Darah","tensi"},{"Catatan","note"}}));
        tambah(Modul("imun", "Imunisasi", "Bidan", {{"Kegiatan","@giat"},{"Balita","@balita"},{"Jenis","@jenis"},{"Tanggal","past"},{"Keterangan","note"}}));
        if (m["posyandu"].data.empty()) {
            m["posyandu"].data.push_back({"1", "Posyandu Melati", "Jl. Contoh No. 1", "Kelurahan Contoh"});
            m["posyandu"].simpan();
        }
        if (m["akun"].data.empty()) {
            const char* a[][4] = {{"admin","admin123","Admin","SIPOS_ADMIN_PASS"},{"kader","kader123","Kader","SIPOS_KADER_PASS"},
                                  {"bidan","bidan123","Bidan","SIPOS_BIDAN_PASS"},{"puskesmas","puskesmas123","Puskesmas","SIPOS_PUSKESMAS_PASS"}};
            bool online = !env("PORT").empty();
            for (int i = 0; i < 4; i++) {
                string sandi = env(a[i][3]);
                if (sandi.empty()) {
                    sandi = online ? acak(12) : a[i][1];   // online: jangan pakai sandi bawaan
                    if (online) cout << "Sandi awal " << a[i][0] << ": " << sandi << endl;
                }
                m["akun"].data.push_back({to_string(i + 1), string("Akun ") + a[i][2], a[i][0], hashSandi(sandi), a[i][2], "1"});
            }
            m["akun"].simpan();
        }
    }
    // Mengembalikan HTML; header tambahan diisi lewat 'kepala'
    string proses(const string& metode, const string& path, Form& q, Form& f, const string& token, bool https, string& kepala) {
        if (path == "/info") {             // UC-14
            string h = "<h1>Informasi Orang Tua</h1><form method=post class='card grid'><label>NIK Ibu<input name=nik required></label><label>Nomor HP<input name=hp required></label><button>Lihat</button></form><p><a href=/>← Halaman login</a></p>";
            if (metode != "POST") return halaman(h, "");
            string kunci = "info:" + f["nik"];
            if (terkunci(kunci)) return halaman(h + "<p class=err>Terlalu banyak percobaan. Tunggu 1 menit.</p>", "");
            for (const Baris& o : m["ortu"].data)
                if (o[2] == f["nik"] && o[4] == f["hp"]) {
                    gagal.erase(kunci);
                    vector<Baris> jadwal;
                    for (const Baris& b : m["giat"].data)
                        if (b[4] == "terjadwal" && b[2] >= waktu("%Y-%m-%d") && b[5] == o[5]) jadwal.push_back(b);
                    h += "<h1>Jadwal</h1><div class=wrap><table><tr><th>Kegiatan<th>Tanggal<th>Lokasi";
                    for (const Baris& b : jadwal) h += "<tr><td>" + esc(b[1]) + "<td>" + esc(b[2]) + "<td>" + esc(b[3]);
                    h += "</table></div><h1>Hasil ukur anak</h1>";
                    for (const Baris& a : m["balita"].data)
                        if (a[4] == o[0]) {
                            h += "<h3>" + esc(a[1]) + "</h3><div class=wrap><table><tr><th>Kegiatan<th>Berat (kg)<th>Tinggi (cm)<th>Status Gizi";
                            for (const Baris& c : m["cekbalita"].data)
                                if (c[2] == a[0]) h += "<tr><td>" + esc(nama("giat", c[1])) + "<td>" + esc(c[3]) + "<td>" + esc(c[4]) + "<td>" + esc(c[5]);
                            h += "</table></div>";
                        }
                    return halaman(h, "");
                }
            catatGagal(kunci);
            return halaman(h + "<p class=err>Data tidak cocok.</p>", "");
        }
        string aman = https ? "; Secure" : "";
        if (path == "/login" && metode == "POST") {   // UC-01
            string kunci = "login:" + kecil(f["u"]);
            if (terkunci(kunci)) return halaman(login("<p class=err>Login dibatasi. Tunggu 1 menit.</p>"), "");
            for (const Baris& a : m["akun"].data)
                if (a[2] == f["u"] && cocokSandi(f["p"], a[3])) {
                    string t = acak(40);
                    sesi[t] = {a[0], a[2], a[4], time(0) + 1800}; gagal.erase(kunci);
                    kepala = "Set-Cookie: s=" + t + "; HttpOnly; SameSite=Strict" + aman + "\r\nLocation: /\r\n";
                    return "";
                }
            catatGagal(kunci);
            return halaman(login("<p class=err>Username atau kata sandi salah.</p>"), "");
        }
        if (path == "/logout") { sesi.erase(token); kepala = "Location: /\r\n"; return ""; }
        if (!sesi.count(token)) return halaman(login(""), "");
        if (time(0) > sesi[token].akhir) { sesi.erase(token); return halaman(login("<p class=err>Sesi berakhir, silakan masuk lagi.</p>"), ""); }
        sesi[token].akhir = time(0) + 1800;
        Sesi u = sesi[token];
        string level = u.level;

        if (path == "/m" && m.count(q["k"]) && m[q["k"]].peran == level) {
            Modul& x = m[q["k"]];
            string pesan;
            if (metode == "POST") {
                pesan = simpanData(x, f, u);
                if (pesan.empty()) { kepala = "Location: /m?k=" + x.kunci + "&ok=1\r\n"; return ""; }
                pesan = "<p class=err>" + esc(pesan) + "</p>";
            } else if (q["ok"] == "1") pesan = "<p class=card>✔ Data tersimpan.</p>";
            return halaman("<h1>" + x.judul + "</h1>" + pesan + formulir(x, q["id"]) +
                "<form><input type=hidden name=k value='" + x.kunci + "'><input name=q placeholder='Cari lalu tekan Enter...' value='" + esc(q["q"]) + "'></form>" + tabel(x, q["q"], true, x.data), level);
        }
        if (path == "/laporan" && level == "Puskesmas") return halaman(laporan(q["bulan"], u), level);
        string h = "<h1>Halo, " + esc(u.user) + " 👋</h1><div class=grid>";
        for (const char* k : {"ortu", "balita", "ibu", "giat"})
            h += "<div class=card><span class=big>" + to_string(m[k].data.size()) + "</span>" + m[k].judul + "</div>";
        return halaman(h + "</div>", level);
    }
};

Form urai(const string& s) {           // baca data a=1&b=2
    Form r; istringstream in(s); string p;
    while (getline(in, p, '&')) {
        string d;
        for (size_t i = 0; i < p.size(); i++) {
            if (p[i] == '+') d += ' ';
            else if (p[i] == '%' && i + 2 < p.size()) { d += (char)strtol(p.substr(i + 1, 2).c_str(), 0, 16); i += 2; }
            else if (p[i] == '=') d += '\1';
            else d += p[i];
        }
        size_t e = d.find('\1');
        if (e != string::npos) r[d.substr(0, e)] = d.substr(e + 1);
    }
    return r;
}

int main() {
#ifdef _WIN32
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w);
#endif
#ifndef _WIN32
    signal(SIGPIPE, SIG_IGN);       // klien putus tidak mematikan server
#endif
    int port = env("PORT").empty() ? 8080 : atoi(env("PORT").c_str());
    Aplikasi app;
    SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a = sockaddr_in();
    a.sin_family = AF_INET; a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
#ifndef _WIN32
    int ya = 1; setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &ya, sizeof ya);
#endif
    if (bind(s, (sockaddr*)&a, sizeof a) != 0 || listen(s, 10) != 0) {
        cout << "Port " << port << " sedang dipakai. Tutup program lain lalu jalankan lagi." << endl;
        return 1;
    }
    cout << "SIPOS berjalan. Buka http://localhost:" << port << endl;
    while (true) {
        SOCKET c = accept(s, 0, 0);
        if (c == INVALID_SOCKET) continue;
#ifdef _WIN32
        DWORD tv = 1000;
#else
        timeval tv = {1, 0};
#endif
        setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tv, sizeof tv);
        string req; char buf[4096]; int n;
        while ((n = recv(c, buf, sizeof buf, 0)) > 0 && req.size() < 65536) {
            req.append(buf, n);
            size_t h = req.find("\r\n\r\n");
            if (h == string::npos) continue;
            size_t p = kecil(req.substr(0, h)).find("content-length:");
            size_t len = p != string::npos ? atoi(req.c_str() + p + 15) : 0;
            if (req.size() >= h + 4 + len) break;
        }
        size_t h = req.find("\r\n\r\n");
        if (h != string::npos) {
            istringstream in(req); string metode, url, token, kepala;
            in >> metode >> url;
            string kep = kecil(req.substr(0, h + 2));       // nama header tidak peka huruf besar
            size_t ck = kep.find("\ncookie:");
            if (ck != string::npos) {
                size_t akhir = req.find('\r', ck);
                string baris = " " + req.substr(ck + 8, akhir - ck - 8);
                size_t t = baris.find(" s=");
                if (t != string::npos) token = baris.substr(t + 3, baris.find(';', t + 3) - t - 3);
            }
            bool https = kep.find("x-forwarded-proto: https") != string::npos;
            size_t tanya = url.find('?');
            Form q = urai(tanya == string::npos ? "" : url.substr(tanya + 1)), f = urai(req.substr(h + 4));
            string isi = app.proses(metode, url.substr(0, tanya), q, f, token, https, kepala);
            string res = string("HTTP/1.1 ") + (kepala.find("Location") != string::npos ? "303 See Other" : "200 OK") +
                "\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: " +
                to_string(isi.size()) + "\r\n" + kepala + "\r\n" + isi;
            send(c, res.c_str(), (int)res.size(), 0);
        }
        closesocket(c);
    }
}


#include <iostream>
#include <filesystem>
#include <vector>
#include <string>
#include <ncurses.h>
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <chrono>
#include <cstring> 
#include <sstream>
#include <ctime>

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

struct FileItem {
    std::string name;
    bool isDir;
    uintmax_t size;
    std::string perms;
    fs::file_time_type mtime;
};

// Convert permissions to rwx string
std::string perms_to_string(fs::perms p) {
    std::string s = "---------";
    s[0]=(p&fs::perms::owner_read )!=fs::perms::none?'r':'-';
    s[1]=(p&fs::perms::owner_write)!=fs::perms::none?'w':'-';
    s[2]=(p&fs::perms::owner_exec )!=fs::perms::none?'x':'-';
    s[3]=(p&fs::perms::group_read )!=fs::perms::none?'r':'-';
    s[4]=(p&fs::perms::group_write)!=fs::perms::none?'w':'-';
    s[5]=(p&fs::perms::group_exec )!=fs::perms::none?'x':'-';
    s[6]=(p&fs::perms::others_read)!=fs::perms::none?'r':'-';
    s[7]=(p&fs::perms::others_write)!=fs::perms::none?'w':'-';
    s[8]=(p&fs::perms::others_exec )!=fs::perms::none?'x':'-';
    return s;
}

// Convert to numeric permissions 
fs::perms numeric_to_perms(int n){
    fs::perms p=fs::perms::none;
    int o=(n/100)%10,g=(n/10)%10,ot=n%10;
    auto add=[&](int t,fs::perms r,fs::perms w,fs::perms x){
        if(t&4)p|=r; if(t&2)p|=w; if(t&1)p|=x;
    };
    add(o,fs::perms::owner_read,fs::perms::owner_write,fs::perms::owner_exec);
    add(g,fs::perms::group_read,fs::perms::group_write,fs::perms::group_exec);
    add(ot,fs::perms::others_read,fs::perms::others_write,fs::perms::others_exec);
    return p;
}

// Convert file time to readable string
std::string time_to_string(const fs::file_time_type &ft) {
    using namespace std::chrono;
    auto s = time_point_cast<system_clock::duration>(ft - fs::file_time_type::clock::now()
        + std::chrono::system_clock::now());
    std::time_t tt = std::chrono::system_clock::to_time_t(s);
    char buf[64];
    std::strftime(buf, sizeof(buf), "%F %T", std::localtime(&tt));
    return std::string(buf);
}

// Convert bytes to human-readable sizes
std::string human_size(uintmax_t size) {
    const char *units[] = {"B", "KB", "MB", "GB", "TB"};
    double n = (double)size;
    int i = 0;
    while (n >= 1024.0 && i < 4) { n /= 1024.0; ++i; }
    std::ostringstream os;
    os << std::fixed << std::setprecision(n < 10 ? 2 : (n < 100 ? 1 : 0)) << n << units[i];
    return os.str();
}

// Main File Explorer class
class FileExplorer {
    fs::path currentPath;
    std::vector<FileItem> items;
    int cursor=0;
    fs::path clipboardPath;
    bool isCopy=false,isCut=false;
    std::string statusMsg;
    Clock::time_point statusUntil=Clock::now();

public:
    FileExplorer(){ currentPath=fs::current_path(); loadDir(); }

    // Load all files in current directory
    void loadDir(){
        items.clear();
        for(auto &e:fs::directory_iterator(currentPath)){
            FileItem i;
            i.name=e.path().filename().string();
            i.isDir=e.is_directory();
            std::error_code ec;
            i.size=e.is_regular_file(ec)?e.file_size(ec):0;
            i.perms=perms_to_string(e.status().permissions());
            i.mtime=e.last_write_time(ec);
            items.push_back(i);
        }
        std::sort(items.begin(),items.end(),[](auto&a,auto&b){
            if(a.isDir!=b.isDir) return a.isDir>b.isDir;
            return a.name<b.name;
        });
        cursor=0;
    }

    // Status message display
    void setStatus(const std::string &m,int seconds=4){
        statusMsg=m; statusUntil=Clock::now()+std::chrono::seconds(seconds);
    }

    // Draw the full UI
    void draw(){
        clear();
        int rows,cols; getmaxyx(stdscr,rows,cols);

        // Header
        attron(A_BOLD|COLOR_PAIR(2));
        std::string title=" FILE EXPLORER ";
        mvprintw(0,(cols-title.size())/2,"%s",title.c_str());
        std::string path="Path: "+currentPath.string();
        if((int)path.size()>cols-4) path=path.substr(0,cols-7)+"...";
        mvprintw(1,2,"%s",path.c_str());
        attroff(A_BOLD|COLOR_PAIR(2));

        // Table header
        mvprintw(3,1,"%-40s %-9s %-10s %-20s","Name","Permisions","Size","Modified");

        // File list
        int start=4;
        for(int i=0;i<(int)items.size() && i<rows-8;i++){
            auto &it=items[i];
            bool sel=(i==cursor);
            if(sel) attron(A_REVERSE|COLOR_PAIR(3));
            if(it.isDir) attron(COLOR_PAIR(5)); else attron(COLOR_PAIR(1));

            std::string display=it.name+(it.isDir?"/":"");
            if(display.size()>38) display=display.substr(0,35)+"...";
            mvprintw(start+i,1,"%-40s %-9s %-10s %-20s",
                     display.c_str(), it.perms.c_str(),
                     human_size(it.size).c_str(),
                     time_to_string(it.mtime).c_str());

            if(it.isDir) attroff(COLOR_PAIR(5)); else attroff(COLOR_PAIR(1));
            if(sel) attroff(A_REVERSE|COLOR_PAIR(3));
        }

        // Status
        if(Clock::now()<statusUntil){
            attron(COLOR_PAIR(6));
            mvhline(rows-3,0,' ',cols);
            mvprintw(rows-3,2,"Status: %s",statusMsg.c_str());
            attroff(COLOR_PAIR(6));
        }

        // Help footer
        attron(A_BOLD|COLOR_PAIR(4));
        mvhline(rows-2,0,' ',cols);
        mvprintw(rows-2,1,"UP/DOWN Move | ENTER Open | LEFT Back | n NewFile | m Mkdir | r Rename | d Delete | c Copy | x Cut | v Paste | / Search | p Permisions | q Quit");
        attroff(A_BOLD|COLOR_PAIR(4));

        refresh();
    }

    // Utility: Copy or Cut
    void copyCut(bool cpy){ if(items.empty())return; clipboardPath=currentPath/items[cursor].name; isCopy=cpy; isCut=!cpy; setStatus(cpy?"Copied":"Cut"); }

    // Paste
    void paste(){
        if(clipboardPath.empty()){ setStatus("Clipboard empty"); return; }
        fs::path dest=currentPath/clipboardPath.filename();
        std::error_code ec;
        if(fs::exists(dest,ec)){ setStatus("File exists."); return; }
        if(isCopy) fs::copy(clipboardPath,dest,fs::copy_options::recursive|fs::copy_options::overwrite_existing,ec);
        else if(isCut) fs::rename(clipboardPath,dest,ec);
        if(ec) setStatus("Error during paste."); else { setStatus(isCopy?"Copied.":"Moved."); if(isCut) clipboardPath.clear(); }
        loadDir();
    }

    // Search
    void search(){
        echo(); char q[256];
        mvprintw(LINES-4,0,"Enter search term: "); getstr(q); noecho();
        clear(); int line=2;
        mvprintw(0,0,"Search results for '%s':",q);
        for(auto &p:fs::recursive_directory_iterator(currentPath)){
            if(p.path().filename().string().find(q)!=std::string::npos){
                mvprintw(line++,2,"%s",p.path().string().c_str());
                if(line>=LINES-2){ mvprintw(line,2,"--More--"); getch(); clear(); line=2; }
            }
        }
        mvprintw(line+1,2,"Press any key to return...");
        getch(); loadDir();
    }

    // Change permissions
    void changePerms(){
        if(items.empty()) return;
        clear();
        mvprintw(0,0,"Common permission codes:");
        mvprintw(1,2,"644 = rw-r--r--   (Owner read/write, others read)");
        mvprintw(2,2,"755 = rwxr-xr-x   (Owner full, others read/exec)");
        mvprintw(3,2,"777 = rwxrwxrwx   (Everyone full)");
        mvprintw(5,0,"Enter numeric permission (e.g., 755): ");
        echo(); char buf[16]; getstr(buf); noecho();
        int val=atoi(buf);
        fs::permissions(currentPath/items[cursor].name,numeric_to_perms(val),fs::perm_options::replace);
        setStatus("Permissions changed."); loadDir();
    }

    // Create new file
    void createFile(){
        echo(); char buf[256]; mvprintw(LINES-4,1,"New file name: "); getstr(buf); noecho();
        if(strlen(buf)==0){ setStatus("Cancelled"); return; }
        std::ofstream((currentPath/buf).string());
        setStatus("File created."); loadDir();
    }

    // Create directory
    void createDir(){
        echo(); char buf[256]; mvprintw(LINES-4,1,"New directory name: "); getstr(buf); noecho();
        if(strlen(buf)==0){ setStatus("Cancelled"); return; }
        fs::create_directory(currentPath/buf);
        setStatus("Directory created."); loadDir();
    }

    // Rename item
    void renameItem(){
        if(items.empty()) return;
        echo(); char buf[256]; mvprintw(LINES-4,1,"Rename to: "); getstr(buf); noecho();
        if(strlen(buf)==0){ setStatus("Cancelled"); return; }
        fs::rename(currentPath/items[cursor].name,currentPath/buf);
        setStatus("Renamed."); loadDir();
    }

    // Delete item
    void deleteItem(){
        if(items.empty()) return;
        fs::remove_all(currentPath/items[cursor].name);
        setStatus("Deleted."); loadDir();
    }

    // Run event loop
    void run(){
        initscr(); noecho(); keypad(stdscr,TRUE); curs_set(0); start_color();
        init_pair(1,COLOR_WHITE,COLOR_BLACK);
        init_pair(2,COLOR_YELLOW,COLOR_BLACK);
        init_pair(3,COLOR_BLACK,COLOR_CYAN);
        init_pair(4,COLOR_GREEN,COLOR_BLACK);
        init_pair(5,COLOR_BLUE,COLOR_BLACK);
        init_pair(6,COLOR_MAGENTA,COLOR_BLACK);

        setStatus("Ready");
        draw();

        int ch;
        while((ch=getch())!='q'){
            switch(ch){
                case KEY_UP: if(cursor>0)cursor--; break;
                case KEY_DOWN: if(cursor<(int)items.size()-1)cursor++; break;
                case 10: if(!items.empty()&&items[cursor].isDir){ currentPath/=items[cursor].name; loadDir(); setStatus("Entered directory."); } break;
                case KEY_LEFT: if(currentPath.has_parent_path()){ currentPath=currentPath.parent_path(); loadDir(); setStatus("Back to parent."); } break;
                case 'n': createFile(); break;
                case 'm': createDir(); break;
                case 'r': renameItem(); break;
                case 'd': deleteItem(); break;
                case 'c': copyCut(true); break;
                case 'x': copyCut(false); break;
                case 'v': paste(); break;
                case '/': search(); break;
                case 'p': changePerms(); break;
                default: break;
            }
            draw();
        }
        endwin();
    }
};

int main(){
    FileExplorer e;
    e.run();
    return 0;
}

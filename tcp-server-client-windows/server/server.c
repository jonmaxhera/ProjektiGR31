#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <winsock2.h>
#include <windows.h>
#include <time.h>
#include <direct.h>
#include <sys/stat.h>

#pragma comment(lib, "ws2_32.lib")

#define MAX_CLIENTS 10
#define BUFFER_SIZE 1024
#define TIMEOUT_SECONDS 120
#define STATS_FILE "server_stats.txt"

typedef struct {
    SOCKET socket;
    char ip[16];
    int message_count;
    long long bytes_received;
    long long bytes_sent;
    time_t last_activity;
    int is_admin;
    int active;
} ClientInfo;

typedef struct {
    int active_connections;
    ClientInfo clients[MAX_CLIENTS];
    long long total_bytes_received;
    long long total_bytes_sent;
    int total_messages;
    CRITICAL_SECTION lock;
} ServerStats;

ServerStats stats;
int server_running = 1;

void initialize_stats() {
    stats.active_connections = 0;
    stats.total_bytes_received = 0;
    stats.total_bytes_sent = 0;
    stats.total_messages = 0;
    InitializeCriticalSection(&stats.lock);
    memset(stats.clients, 0, sizeof(stats.clients));
}

void update_stats_file() {
    EnterCriticalSection(&stats.lock);
    
    FILE *file = fopen(STATS_FILE, "w");
    if (file) {
        fprintf(file, "=== SERVER STATISTICS ===\n");
        fprintf(file, "Timestamp: %s", ctime(&(time_t){time(NULL)}));
        fprintf(file, "Active connections: %d\n", stats.active_connections);
        fprintf(file, "Total messages: %d\n", stats.total_messages);
        fprintf(file, "Total bytes received: %lld\n", stats.total_bytes_received);
        fprintf(file, "Total bytes sent: %lld\n", stats.total_bytes_sent);
        fprintf(file, "\n=== ACTIVE CLIENTS ===\n");
        
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (stats.clients[i].active) {
                fprintf(file, "Client %d: IP=%s, Messages=%d, Received=%lld bytes, Sent=%lld bytes\n",
                    i, stats.clients[i].ip, stats.clients[i].message_count,
                    stats.clients[i].bytes_received, stats.clients[i].bytes_sent);
            }
        }
        fclose(file);
    }
    
    LeaveCriticalSection(&stats.lock);
}

void print_stats() {
    EnterCriticalSection(&stats.lock);
    
    printf("\n=== SERVER STATISTICS ===\n");
    printf("Active connections: %d\n", stats.active_connections);
    printf("Total messages: %d\n", stats.total_messages);
    printf("Total bytes received: %lld\n", stats.total_bytes_received);
    printf("Total bytes sent: %lld\n", stats.total_bytes_sent);
    printf("\n=== ACTIVE CLIENTS ===\n");
    
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (stats.clients[i].active) {
            printf("Client %d: IP=%s, Messages=%d, Received=%lld bytes, Sent=%lld bytes, Admin=%s\n",
                i, stats.clients[i].ip, stats.clients[i].message_count,
                stats.clients[i].bytes_received, stats.clients[i].bytes_sent,
                stats.clients[i].is_admin ? "Yes" : "No");
        }
    }
    
    LeaveCriticalSection(&stats.lock);
}

int add_client(SOCKET client_socket, char *client_ip, int is_admin) {
    EnterCriticalSection(&stats.lock);
    
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (!stats.clients[i].active) {
            stats.clients[i].socket = client_socket;
            strcpy(stats.clients[i].ip, client_ip);
            stats.clients[i].message_count = 0;
            stats.clients[i].bytes_received = 0;
            stats.clients[i].bytes_sent = 0;
            stats.clients[i].last_activity = time(NULL);
            stats.clients[i].is_admin = is_admin;
            stats.clients[i].active = 1;
            stats.active_connections++;
            
            LeaveCriticalSection(&stats.lock);
            return i;
        }
    }
    
    LeaveCriticalSection(&stats.lock);
    return -1;
}

void remove_client(int client_index) {
    EnterCriticalSection(&stats.lock);
    
    if (client_index >= 0 && client_index < MAX_CLIENTS && stats.clients[client_index].active) {
        stats.clients[client_index].active = 0;
        stats.active_connections--;
    }
    
    LeaveCriticalSection(&stats.lock);
}

void update_client_activity(int client_index, int bytes_received, int bytes_sent) {
    EnterCriticalSection(&stats.lock);
    
    if (client_index >= 0 && client_index < MAX_CLIENTS && stats.clients[client_index].active) {
        stats.clients[client_index].last_activity = time(NULL);
        stats.clients[client_index].message_count++;
        stats.clients[client_index].bytes_received += bytes_received;
        stats.clients[client_index].bytes_sent += bytes_sent;
        
        stats.total_messages++;
        stats.total_bytes_received += bytes_received;
        stats.total_bytes_sent += bytes_sent;
    }
    
    LeaveCriticalSection(&stats.lock);
}

void check_timeouts() {
    time_t current_time = time(NULL);
    
    EnterCriticalSection(&stats.lock);
    
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (stats.clients[i].active) {
            if (difftime(current_time, stats.clients[i].last_activity) > TIMEOUT_SECONDS) {
                printf("Client %s timed out. Closing connection.\n", stats.clients[i].ip);
                closesocket(stats.clients[i].socket);
                stats.clients[i].active = 0;
                stats.active_connections--;
            }
        }
    }
    
    LeaveCriticalSection(&stats.lock);
}

void list_files(SOCKET client_socket, const char *path) {
    char buffer[BUFFER_SIZE] = {0};
    WIN32_FIND_DATA find_file_data;
    HANDLE hFind;
    char search_path[MAX_PATH];
    
    snprintf(search_path, MAX_PATH, "%s\\*", path);
    
    hFind = FindFirstFile(search_path, &find_file_data);
    if (hFind == INVALID_HANDLE_VALUE) {
        strcpy(buffer, "ERROR: Cannot list directory");
        send(client_socket, buffer, strlen(buffer), 0);
        return;
    }
    
    strcpy(buffer, "Directory listing:\n");
    send(client_socket, buffer, strlen(buffer), 0);
    
    do {
        if (strcmp(find_file_data.cFileName, ".") != 0 && strcmp(find_file_data.cFileName, "..") != 0) {
            snprintf(buffer, BUFFER_SIZE, "%s%s\n", 
                    (find_file_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? "[DIR]  " : "[FILE] ",
                    find_file_data.cFileName);
            send(client_socket, buffer, strlen(buffer), 0);
        }
    } while (FindNextFile(hFind, &find_file_data) != 0);
    
    FindClose(hFind);
    strcpy(buffer, "END");
    send(client_socket, buffer, strlen(buffer), 0);
}

void read_file(SOCKET client_socket, const char *filename) {
    FILE *file = fopen(filename, "rb");
    char buffer[BUFFER_SIZE];
    
    if (!file) {
        strcpy(buffer, "ERROR: Cannot open file");
        send(client_socket, buffer, strlen(buffer), 0);
        return;
    }
    
    strcpy(buffer, "FILE_CONTENT:");
    send(client_socket, buffer, strlen(buffer), 0);
    
    int bytes_read;
    while ((bytes_read = fread(buffer, 1, BUFFER_SIZE, file)) > 0) {
        send(client_socket, buffer, bytes_read, 0);
    }
    
    fclose(file);
    
    strcpy(buffer, "END_FILE");
    send(client_socket, buffer, strlen(buffer), 0);
}

void file_info(SOCKET client_socket, const char *filename) {
    struct stat file_stat;
    char buffer[BUFFER_SIZE];
    
    if (stat(filename, &file_stat) != 0) {
        strcpy(buffer, "ERROR: Cannot get file info");
        send(client_socket, buffer, strlen(buffer), 0);
        return;
    }
    
    snprintf(buffer, BUFFER_SIZE, 
             "File: %s\nSize: %lld bytes\nCreated: %sModified: %s",
             filename, (long long)file_stat.st_size,
             ctime(&file_stat.st_ctime), ctime(&file_stat.st_mtime));
    
    send(client_socket, buffer, strlen(buffer), 0);
}

void search_files(SOCKET client_socket, const char *keyword) {
    char buffer[BUFFER_SIZE];
    WIN32_FIND_DATA find_file_data;
    HANDLE hFind;
    
    hFind = FindFirstFile("*", &find_file_data);
    if (hFind == INVALID_HANDLE_VALUE) {
        strcpy(buffer, "ERROR: Cannot search files");
        send(client_socket, buffer, strlen(buffer), 0);
        return;
    }
    
    strcpy(buffer, "Search results:\n");
    send(client_socket, buffer, strlen(buffer), 0);
    
    int found = 0;
    do {
        if (strstr(find_file_data.cFileName, keyword) != NULL) {
            snprintf(buffer, BUFFER_SIZE, "%s%s\n", 
                    (find_file_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? "[DIR]  " : "[FILE] ",
                    find_file_data.cFileName);
            send(client_socket, buffer, strlen(buffer), 0);
            found = 1;
        }
    } while (FindNextFile(hFind, &find_file_data) != 0);
    
    if (!found) {
        strcpy(buffer, "No files found matching the keyword\n");
        send(client_socket, buffer, strlen(buffer), 0);
    }
    
    FindClose(hFind);
    
    strcpy(buffer, "END_SEARCH");
    send(client_socket, buffer, strlen(buffer), 0);
}

void handle_admin_command(SOCKET client_socket, int client_index, const char *command) {
    char buffer[BUFFER_SIZE];
    char cmd[100], param1[256], param2[256];
    
    sscanf(command, "%s %s %s", cmd, param1, param2);
    
    if (strcmp(cmd, "/list") == 0) {
        list_files(client_socket, ".");
    }
    else if (strcmp(cmd, "/read") == 0) {
        read_file(client_socket, param1);
    }
    else if (strcmp(cmd, "/info") == 0) {
        file_info(client_socket, param1);
    }
    else if (strcmp(cmd, "/search") == 0) {
        search_files(client_socket, param1);
    }
    else if (strcmp(cmd, "/delete") == 0) {
        if (remove(param1) == 0) {
            strcpy(buffer, "File deleted successfully");
        } else {
            strcpy(buffer, "ERROR: Cannot delete file");
        }
        send(client_socket, buffer, strlen(buffer), 0);
    }
    else {
        strcpy(buffer, "UNKNOWN_COMMAND");
        send(client_socket, buffer, strlen(buffer), 0);
    }
}

DWORD WINAPI client_handler(LPVOID param) {
    SOCKET client_socket = (SOCKET)param;
    struct sockaddr_in client_addr;
    int addr_len = sizeof(client_addr);
    char client_ip[16];
    char buffer[BUFFER_SIZE];
    int bytes_received;
    int is_admin = 0;
    
    getpeername(client_socket, (struct sockaddr*)&client_addr, &addr_len);
    strcpy(client_ip, inet_ntoa(client_addr.sin_addr));
    
    // First message determines if admin
    bytes_received = recv(client_socket, buffer, BUFFER_SIZE - 1, 0);
    if (bytes_received > 0) {
        buffer[bytes_received] = '\0';
        if (strcmp(buffer, "ADMIN_CONNECTION") == 0) {
            is_admin = 1;
            printf("Admin client connected from %s\n", client_ip);
        } else {
            printf("Regular client connected from %s\n", client_ip);
        }
    }
    
    int client_index = add_client(client_socket, client_ip, is_admin);
    if (client_index == -1) {
        printf("Too many connections. Rejecting client from %s\n", client_ip);
        closesocket(client_socket);
        return 0;
    }
    
    printf("Client %s connected successfully. Admin: %s\n", client_ip, is_admin ? "Yes" : "No");
    
    while (server_running) {
        bytes_received = recv(client_socket, buffer, BUFFER_SIZE - 1, 0);
        
        if (bytes_received > 0) {
            buffer[bytes_received] = '\0';
            update_client_activity(client_index, bytes_received, 0);
            
            printf("Received from %s: %s\n", client_ip, buffer);
            
            if (strcmp(buffer, "STATS") == 0) {
                update_stats_file();
                char stats_msg[100];
                snprintf(stats_msg, sizeof(stats_msg), "Stats updated to %s", STATS_FILE);
                send(client_socket, stats_msg, strlen(stats_msg), 0);
                update_client_activity(client_index, 0, strlen(stats_msg));
            }
            else if (strcmp(buffer, "QUIT") == 0) {
                break;
            }
            else if (is_admin) {
                handle_admin_command(client_socket, client_index, buffer);
            }
            else {
                // Regular clients can only read basic info
                if (strncmp(buffer, "/list", 5) == 0) {
                    list_files(client_socket, ".");
                }
                else if (strncmp(buffer, "/read", 5) == 0) {
                    char filename[256];
                    sscanf(buffer, "/read %s", filename);
                    read_file(client_socket, filename);
                }
                else if (strncmp(buffer, "/info", 5) == 0) {
                    char filename[256];
                    sscanf(buffer, "/info %s", filename);
                    file_info(client_socket, filename);
                }
                else {
                    strcpy(buffer, "ACCESS_DENIED: Regular clients have limited permissions");
                    send(client_socket, buffer, strlen(buffer), 0);
                    update_client_activity(client_index, 0, strlen(buffer));
                }
            }
        }
        else if (bytes_received == 0) {
            printf("Client %s disconnected\n", client_ip);
            break;
        }
        else {
            printf("Error receiving data from %s\n", client_ip);
            break;
        }
    }
    
    remove_client(client_index);
    closesocket(client_socket);
    printf("Client %s disconnected\n", client_ip);
    return 0;
}

DWORD WINAPI timeout_checker(LPVOID param) {
    while (server_running) {
        Sleep(10000); // Check every 10 seconds
        check_timeouts();
        update_stats_file();
    }
    return 0;
}

DWORD WINAPI stats_monitor(LPVOID param) {
    while (server_running) {
        printf("\nPress ENTER to view server statistics...\n");
        getchar();
        print_stats();
        update_stats_file();
    }
    return 0;
}

int main(int argc, char *argv[]) {
    WSADATA wsa_data;
    SOCKET server_socket, client_socket;
    struct sockaddr_in server_addr, client_addr;
    int addr_len = sizeof(client_addr);
    char *server_ip = "127.0.0.1";
    int server_port = 8080;
    
    // Parse command line arguments
    if (argc >= 2) {
        server_ip = argv[1];
    }
    if (argc >= 3) {
        server_port = atoi(argv[2]);
    }
    
    printf("Initializing Winsock...\n");
    if (WSAStartup(MAKEWORD(2, 2), &wsa_data) != 0) {
        printf("WSAStartup failed. Error: %d\n", WSAGetLastError());
        return 1;
    }
    
    initialize_stats();
    
    server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket == INVALID_SOCKET) {
        printf("Socket creation failed. Error: %d\n", WSAGetLastError());
        WSACleanup();
        return 1;
    }
    
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = inet_addr(server_ip);
    server_addr.sin_port = htons(server_port);
    
    if (bind(server_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) == SOCKET_ERROR) {
        printf("Bind failed. Error: %d\n", WSAGetLastError());
        closesocket(server_socket);
        WSACleanup();
        return 1;
    }
    
    if (listen(server_socket, MAX_CLIENTS) == SOCKET_ERROR) {
        printf("Listen failed. Error: %d\n", WSAGetLastError());
        closesocket(server_socket);
        WSACleanup();
        return 1;
    }
    
    printf("Server started on %s:%d\n", server_ip, server_port);
    printf("Maximum connections: %d\n", MAX_CLIENTS);
    printf("Timeout: %d seconds\n", TIMEOUT_SECONDS);
    printf("Press Ctrl+C to stop the server\n");
    
    // Start timeout checker thread
    CreateThread(NULL, 0, timeout_checker, NULL, 0, NULL);
    
    // Start stats monitor thread
    CreateThread(NULL, 0, stats_monitor, NULL, 0, NULL);
    
    while (server_running) {
        client_socket = accept(server_socket, (struct sockaddr*)&client_addr, &addr_len);
        if (client_socket == INVALID_SOCKET) {
            printf("Accept failed. Error: %d\n", WSAGetLastError());
            continue;
        }
        
        if (stats.active_connections >= MAX_CLIENTS) {
            printf("Connection rejected - maximum clients reached\n");
            char *msg = "SERVER_FULL: Maximum connections reached";
            send(client_socket, msg, strlen(msg), 0);
            closesocket(client_socket);
            continue;
        }
        
        CreateThread(NULL, 0, client_handler, (LPVOID)client_socket, 0, NULL);
    }
    
    closesocket(server_socket);
    WSACleanup();
    DeleteCriticalSection(&stats.lock);
    printf("Server stopped\n");
    
    return 0;
}
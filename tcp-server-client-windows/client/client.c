#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <winsock2.h>
#include <windows.h>

#pragma comment(lib, "ws2_32.lib")

#define BUFFER_SIZE 1024

void print_menu(int is_admin) {
    printf("\n=== CLIENT MENU ===\n");
    printf("Available commands:\n");
    printf("/list - List files in server directory\n");
    printf("/read <filename> - Read file content\n");
    printf("/info <filename> - Get file information\n");
    
    if (is_admin) {
        printf("/search <keyword> - Search files\n");
        printf("/delete <filename> - Delete file\n");
        printf("=== ADMIN PRIVILEGES ===\n");
    }
    
    printf("STATS - Get server statistics\n");
    printf("QUIT - Exit client\n");
    printf("Enter command: ");
}

int main(int argc, char *argv[]) {
    WSADATA wsa_data;
    SOCKET client_socket;
    struct sockaddr_in server_addr;
    char buffer[BUFFER_SIZE];
    int bytes_received;
    char server_ip[16] = "127.0.0.1";
    int server_port = 8080;
    int is_admin = 0;
    char choice;
    
    if (argc >= 2) {
        strcpy(server_ip, argv[1]);
    }
    if (argc >= 3) {
        server_port = atoi(argv[2]);
    }
    
    printf("Connect as admin? (y/n): ");
    scanf("%c", &choice);
    getchar(); // Clear newline
    
    is_admin = (choice == 'y' || choice == 'Y');
    
    printf("Initializing Winsock...\n");
    if (WSAStartup(MAKEWORD(2, 2), &wsa_data) != 0) {
        printf("WSAStartup failed. Error: %d\n", WSAGetLastError());
        return 1;
    }
    
    client_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (client_socket == INVALID_SOCKET) {
        printf("Socket creation failed. Error: %d\n", WSAGetLastError());
        WSACleanup();
        return 1;
    }
    
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = inet_addr(server_ip);
    server_addr.sin_port = htons(server_port);
    
    printf("Connecting to server %s:%d...\n", server_ip, server_port);
    if (connect(client_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) == SOCKET_ERROR) {
        printf("Connection failed. Error: %d\n", WSAGetLastError());
        closesocket(client_socket);
        WSACleanup();
        return 1;
    }
    
    // Send connection type
    if (is_admin) {
        send(client_socket, "ADMIN_CONNECTION", strlen("ADMIN_CONNECTION"), 0);
        printf("Connected as ADMIN with full privileges\n");
    } else {
        send(client_socket, "REGULAR_CONNECTION", strlen("REGULAR_CONNECTION"), 0);
        printf("Connected as REGULAR user with read-only permissions\n");
    }
    
    printf("Successfully connected to server!\n");
    
    while (1) {
        print_menu(is_admin);
        
        fgets(buffer, BUFFER_SIZE, stdin);
        buffer[strcspn(buffer, "\n")] = 0; // Remove newline
        
        if (strlen(buffer) == 0) {
            continue;
        }
        
        if (strcmp(buffer, "QUIT") == 0) {
            send(client_socket, buffer, strlen(buffer), 0);
            break;
        }
        
        // Send command to server
        send(client_socket, buffer, strlen(buffer), 0);
        
        // Receive and display response
        printf("Server response:\n");
        while (1) {
            bytes_received = recv(client_socket, buffer, BUFFER_SIZE - 1, 0);
            if (bytes_received > 0) {
                buffer[bytes_received] = '\0';
                
                if (strcmp(buffer, "END") == 0 || 
                    strcmp(buffer, "END_FILE") == 0 || 
                    strcmp(buffer, "END_SEARCH") == 0) {
                    break;
                }
                
                if (strncmp(buffer, "FILE_CONTENT:", 13) == 0) {
                    printf("%s", buffer + 13);
                } else {
                    printf("%s", buffer);
                }
                
                // Small delay for admin priority (faster response)
                if (is_admin) {
                    Sleep(50);
                } else {
                    Sleep(100);
                }
            } else {
                break;
            }
        }
        printf("\n");
    }
    
    closesocket(client_socket);
    WSACleanup();
    printf("Disconnected from server\n");
    
    return 0;
}
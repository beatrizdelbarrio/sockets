#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>

#define PUERTO 7083
#define TAM_BUFFER 65507

int main(int argc, char *argv[]) {
    FILE *f, *ficheroSalida;
    char contenido[4096];     // todo el fichero de órdenes
    char *lineas[50];         
    char *linea;
    int leidos, numLineas, i;
    int s;
    struct sockaddr_in dirRemota, dirLocal;
    struct addrinfo hints, *res;
    socklen_t tamDirLocal;
    char peticion[5000];
    char cabeceraConexion[40];
    char *orden, *fichero, *keep;
    char respuesta[TAM_BUFFER];
    char nombreFicheroSalida[100];
    ssize_t recibidos, nBytes;
    int abierto; //1 socket abierto, 0 socket cerrado
    char *finalCabecera, *contLen;
    int total;


    // 1) comprobar los parámetros: ./cliente host TCP|UDP ordenes.txt
    if (argc != 4) {
        printf("Uso: %s host TCP|UDP ordenes.txt\n", argv[0]);
        exit(1);
    }
    if(strcmp(argv[2], "TCP") == 0 ) {
        s = socket(AF_INET, SOCK_STREAM, 0);
    }else if(strcmp(argv[2], "UDP") == 0 ) {
        s = socket(AF_INET, SOCK_DGRAM, 0);
    }else {
        printf("Error: el segundo parámetro debe ser TCP o UDP\n");
        exit(1);
    }

    if (s == -1) {
        perror("Error al crear el socket");
        exit(1);
    }

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    if(getaddrinfo(argv[1], NULL, &hints, &res) != 0) {
        printf("Error al resolver el host %s\n", argv[1]);
        close(s);
        exit(1);
    }

    memset(&dirRemota, 0, sizeof(dirRemota));
    dirRemota.sin_family = AF_INET;
    dirRemota.sin_port = htons(PUERTO);
    dirRemota.sin_addr = ((struct sockaddr_in *)res->ai_addr)->sin_addr;
    freeaddrinfo(res);

    if(strcmp(argv[2], "TCP") == 0 ) {
        if(connect(s, (struct sockaddr *)&dirRemota, sizeof(dirRemota)) == -1) {
            perror("Error al conectar con el servidor");
            close(s);
            exit(1);
        }
        abierto = 1; // socket abierto
        printf("conectado por TCP\n");    
    }else if(strcmp(argv[2], "UDP") == 0 ) {
        abierto = 1;
        printf ("conectado por UDP\n");
    }else{
        printf("Error: el segundo parámetro debe ser TCP o UDP\n");
        exit(1);    
    }

    // 2) abrir el fichero y leerlo entero
    f = fopen(argv[3], "r");
    if (f == NULL) {
        perror("Error al abrir el fichero de órdenes");
        exit(1);
    }
    leidos = fread(contenido, 1, sizeof(contenido) - 1, f);
    fclose(f);
    contenido[leidos] = '\0';

    // 3) trocear en líneas 
    numLineas = 0;
    linea = strtok(contenido, "\r\n");
    while (linea != NULL && numLineas < 50) {
        lineas[numLineas] = linea;
        numLineas++;
        linea = strtok(NULL, "\r\n");
    }

    ficheroSalida = NULL; 

    // 4) comprobamos lo leído
    for (i = 0; i < numLineas; i++) {                        // <<< CAMBIO 2
        orden = strtok(lineas[i], " ");                      // GET
        fichero = strtok(NULL, " ");                         // /index.html
        keep = strtok(NULL, " ");                           // k, c o NULL si no hay

        if (orden == NULL || fichero == NULL) {
            printf("Orden mal escrita: %s\n", lineas[i]);
        } else {
            if (keep != NULL && strcmp(keep, "k") == 0) {
                strcpy(cabeceraConexion, "Connection: keep-alive\r\n");
            } else if (keep != NULL && strcmp(keep, "c") == 0) {
                strcpy(cabeceraConexion, "Connection: close\r\n");
            } else {
                strcpy(cabeceraConexion, "");                     // sin letra: no ponemos nada
            }

            sprintf(peticion, "%s %s HTTP/1.1\r\nHost: %s\r\n%s\r\n",
                    orden, fichero, argv[1], cabeceraConexion);

        
        if((strcmp(argv[2], "TCP") == 0 ) && abierto == 0) {
            s = socket(AF_INET, SOCK_STREAM, 0);
            if (s == -1) {
                perror("Error al crear el socket");
                exit(1);
            }
            if(connect(s, (struct sockaddr *)&dirRemota, sizeof(dirRemota)) == -1) {
                perror("Error al conectar con el servidor");
                close(s);
                exit(1);
            }
            abierto = 1; // socket abierto  
            fprintf(ficheroSalida, "Reconectado por TCP\n");
        }

            if(strcmp(argv[2], "TCP") == 0 ) {
                send(s, peticion, strlen(peticion), 0);

            }else{
                sendto(s, peticion, strlen(peticion), 0, (struct sockaddr *)&dirRemota, sizeof(dirRemota));
            }


            if(ficheroSalida == NULL) {
                tamDirLocal = sizeof(dirLocal);
                getsockname(s, (struct sockaddr *)&dirLocal, &tamDirLocal);
                sprintf(nombreFicheroSalida, "%d.txt", ntohs(dirLocal.sin_port));
                ficheroSalida = fopen(nombreFicheroSalida, "w");
                if (ficheroSalida == NULL) {
                    perror("Error al crear el fichero de salida");
                    exit(1);        
                }
            }

            fprintf(ficheroSalida, "Petición enviada:\n%s\n", peticion);

            if(strcmp(argv[2], "TCP") == 0 ) {
                recibidos = recv(s, respuesta, sizeof(respuesta)-1, 0);
            }else{
                recibidos = recvfrom(s, respuesta, sizeof(respuesta)-1, 0, NULL, NULL);
            }



            if(recibidos <= 0){
                fprintf(ficheroSalida, "Error al recibir la respuesta del servidor\n");
                if(strcmp(argv[2], "TCP") == 0 ) {
                    close(s);
                    abierto = 0; // socket cerrado
                }
                
            }else{
                respuesta[recibidos] = '\0';
                if(strcmp(argv[2], "TCP")==0){
                    finalCabecera = strstr(respuesta, "\r\n\r\n");
                    contLen = strstr(respuesta, "Content-Lenght: ");
                    if((finalCabecera != NULL)&&(contLen != NULL)){
                        total = (int)(finalCabecera - respuesta) +4 + atoi(contLen +16);
                        while(recibidos<total){
                            nBytes=recv(s, respuesta + recibidos, sizeof(respuesta)-1-recibidos, 0);
                            if(nBytes <= 0){
                                total = recibidos;
                            }else{
                                recibidos = recibidos +nBytes;
                            }
                        }
                        respuesta[recibidos] = '\0';
                    }


                }
                fprintf(ficheroSalida, "Respuesta recibida:\n%s\n", respuesta);
                if(strcmp(argv[2], "TCP") == 0 && strstr(respuesta, "Connection: close") != NULL) {
                    close(s);
                    abierto = 0; // socket cerrado
                }
            }
        }    


    }

    if(abierto ==1) {
        close(s);
    }
    if(ficheroSalida != NULL) {
        fclose(ficheroSalida);
    }   
    return 0;
}

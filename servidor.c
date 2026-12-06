#include <sys/types.h>
#include <sys/socket.h>
#include <sys/errno.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <netdb.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/wait.h>


#define PUERTO 7083
#define TAM_BUFFER 65507

int FIN = 0;
void finalizar(int sig) {
    printf("Servidor finalizando...\n");
    FIN = 1;
    exit(0);
}
void alarma(int sig) {
    printf("timeout: cierro la conexión\n");
    exit(0);
}

//escribe una línea en peticiones.log
void escribirLog(struct sockaddr_in *dir, char *protocolo, char *objeto, char *resultado) {
    FILE *ficheroLog;
    time_t timevar;                       
    char *fecha;
    char host[256];

    time(&timevar);
    fecha = ctime(&timevar);             
    fecha[strlen(fecha) - 1] = '\0';      // quitamos el \n del final

    // nombre del host; si no se puede, la IP en formato decimal punto
    if (getnameinfo((struct sockaddr *)dir, sizeof(*dir), host, sizeof(host), NULL, 0, 0) != 0) {
        inet_ntop(AF_INET, &(dir->sin_addr), host, sizeof(host));  
    }

    ficheroLog = fopen("peticiones.log", "a");    // abrir para añadir
    if (ficheroLog != NULL) {
        fprintf(ficheroLog, "%s | %s | %s | %s | %d | %s | %s\n",
                fecha, host, inet_ntoa(dir->sin_addr), protocolo,
                ntohs(dir->sin_port), objeto, resultado);
        fclose(ficheroLog);                       // cerrar siempre
    }
}


int main(int argc, char *argv[]) {   

    int ls, sUDP, sNuevo;
    struct sockaddr_in dirLocalTCP,dirLocalUDP, dirRemota;
    socklen_t tamDirRemota;
    char datos[TAM_BUFFER];
    ssize_t recibidos;
    char *linea, *orden, *fichero;
    struct sigaction sa;
    pid_t pid;
    fd_set conjunto;
    FILE *f;
    char ruta[256];
    char cuerpo[TAM_BUFFER -1024];
    char respuestaHTTP[TAM_BUFFER];
    int leidos, seguir, cierre;
    char conexion[80];

    //creamos el ls socket de TCP
    ls = socket(AF_INET, SOCK_STREAM, 0);
    if (ls == -1) {
        perror("Error al crear el socket TCP");
        exit(1);
    }
    //Dar valor a la dirLocalTCP
    memset(&dirLocalTCP, 0, sizeof(dirLocalTCP));
    dirLocalTCP.sin_family = AF_INET;
    dirLocalTCP.sin_port = htons(PUERTO);
    dirLocalTCP.sin_addr.s_addr = INADDR_ANY;

    //asociamos el socket TCP a la dirección local
    if(bind(ls, (struct sockaddr *)&dirLocalTCP, sizeof(dirLocalTCP)) == -1) {
        perror("Error en el bind del socket TCP");
        close(ls);
        exit(1);
    }

    //ponemos el socket TCP en modo escucha
    tamDirRemota = sizeof(struct sockaddr_in);
    if(listen(ls, 5) == -1) {
        perror("Error en listen");
        close(ls);
        exit(1);
    }
    
    //creamos el socket UDP
    sUDP = socket(AF_INET, SOCK_DGRAM, 0);
    if (sUDP == -1) {
        perror("Error al crear el socket");
        return 1;
    }
    //Dar valor a la dirLocalUDP
    memset(&dirLocalUDP, 0, sizeof(dirLocalUDP));
    dirLocalUDP.sin_family = AF_INET;
    dirLocalUDP.sin_port = htons(PUERTO);
    dirLocalUDP.sin_addr.s_addr = INADDR_ANY;

    // Enlace del socket al puerto 7083
    if (bind(sUDP, (struct sockaddr *)&dirLocalUDP, sizeof(dirLocalUDP)) == -1) {
        perror("Error en el bind");
        close(ls);
        close(sUDP);
        return 1;
    }

    int mayor;
    mayor = ls;
    if(sUDP > mayor) {
        mayor = sUDP;
    }   

    //configuramos las señales para finalizar el servidor
    sa.sa_handler = finalizar;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, NULL);       
    sigaction(SIGTERM, &sa, NULL);
    signal(SIGCHLD, SIG_IGN);

    printf("Servidor TCP y UDP esperando en el puerto %d...\n", PUERTO);

    //modo daemon
    setpgrp();
    switch(fork()){
        case -1:
            perror("Error al crear el daemon");
            close(ls);
            close(sUDP);
            exit(1);
        case 0:
            break;
        default:
            close(ls);
            close(sUDP);
            return 0;
    }


    //bucle hasta que se reciba la señal de finalización
    while (!FIN) {
        //configuramos el conjunto de descriptores para select
        FD_ZERO(&conjunto);
        FD_SET(ls, &conjunto);
        FD_SET(sUDP, &conjunto);

        //esperamos a que haya actividad en alguno de los sockets
        if (select(mayor + 1, &conjunto, NULL, NULL, NULL) == -1) {
            
            if(FIN==0){
                perror("Error en select");
            }
            break;

        }
    
        //comprobamos cual es el que está activo
        if (FD_ISSET(ls, &conjunto)) {
            //aceptamos la conexión TCP entrante
            sNuevo = accept(ls, (struct sockaddr *)&dirRemota, &tamDirRemota);
            if (sNuevo == -1) {
                perror("Error en accept");
            }else{
                printf("Conexión TCP entrante desde %s:%d\n", inet_ntoa(dirRemota.sin_addr), ntohs(dirRemota.sin_port));
                fflush(stdout);
                //creamos un proceso hijo para atender la conexión TCP
                pid = fork();
                switch (pid) {
                    case -1:
                        perror("Error en fork");
                        close(sNuevo);
                        break;
                    case 0:
                        //proceso hijo
                        close(ls);
                        close(sUDP);
                        signal(SIGALRM, alarma);
                        seguir = 1;
                        while(seguir) {
                            //ponemos un timeout de 5 segundos para recibir la petición HTTP
                            alarm(5);  
                            //recibimos la petición HTTP del cliente
                            recibidos = recv(sNuevo, datos, sizeof(datos)-1, 0);
                            alarm(0); //desactivamos la alarma
                            if(recibidos <= 0) {
                                seguir = 0;
                            } else {
                                //procesamos la petición HTTP
                                datos[recibidos] = '\0';
                                //comprobamos que esta bien fotmada
                                if(recibidos >=4 && strcmp(datos + recibidos - 4, "\r\n\r\n") == 0) {
                                    printf("Petición recibida: \n%s",datos);

                                    cierre =0;
                                    //buscamos la cabecera Connection para ver si el cliente quiere cerrar la conexión
                                    if(strstr(datos, "Connection: close") != NULL) {
                                        cierre = 1;
                                        strcpy(conexion, "Connection: close\r\n");
                                    } else {
                                        strcpy(conexion, "Connection: keep-alive\r\nKeep-Alive: timeout=5\r\n");
                                    }


                                    //troceamos la petición en líneas y obtenemos la primera línea
                                    linea = strtok(datos, "\r\n");
                                    if (linea == NULL) {
                                        printf("Petición mal formada: \n");
                                        seguir = 0;
                                    } else {
                                        //obtenemos la orden y el fichero de la primera línea
                                        orden = strtok(linea, " "); //la primera palabra es GET
                                        fichero = strtok(NULL, " "); //la segunda es el fichero ej: /index.html
                                        if (orden == NULL || fichero == NULL) {
                                            printf("Petición mal formada: \n");
                                            seguir = 0;
                                        } else if(strcmp(orden, "GET") == 0) {
                                            //e4sta bien, es la orden GET
                                            printf("Orden: %s, Fichero: %s\n", orden, fichero);
                                            f = NULL;
                                            if((strlen(fichero) < 200)&&(strstr(fichero, "..") == NULL) ){
                                                //si el fichero es distinto de /, abrimos el fichero solicitado
                                                sprintf(ruta, "www%s", fichero);
                                                f = fopen(ruta, "r");
                                            }
                                            if(f == NULL){
                                                printf("Fichero no encontrado: %s\n", fichero);
                                                sprintf(cuerpo, "<html><body><h1>404 Not Found</h1></body></html>");
                                                sprintf(respuestaHTTP,
                                                        "HTTP/1.1 404 Not Found\r\n"
                                                        "Server: Servidor de Camila y Beatriz\r\n"
                                                        "%s"
                                                        "Content-Length: %d\r\n"
                                                        "\r\n"
                                                        "%s", conexion, (int)strlen(cuerpo), cuerpo);
                                                    send(sNuevo, respuestaHTTP, strlen(respuestaHTTP), 0);
                                                    escribirLog(&dirRemota, "TCP", fichero, "ERROR 404 Not Found");
                                            }else{
                                                leidos = fread(cuerpo, 1, sizeof(cuerpo) - 1, f);
                                                fclose(f);
                                                cuerpo[leidos] = '\0';

                                                sprintf(respuestaHTTP,
                                                        "HTTP/1.1 200 OK\r\n"
                                                        "Server: Servidor de Camila y Beatriz\r\n"
                                                        "%s"
                                                        "Content-Length: %d\r\n"
                                                        "\r\n",conexion, leidos);
                                                strcat(respuestaHTTP, cuerpo);
                                                send(sNuevo, respuestaHTTP, strlen(respuestaHTTP), 0);
                                                escribirLog(&dirRemota, "TCP", fichero, "OK");

                                            }
                                            if(cierre == 1){
                                                seguir = 0;
                                            }

                                        }else{
                                            printf("Orden no soportada: \n");
                                            sprintf(cuerpo, "<html><body><h1>501 Not Implemented</h1></body></html>");
                                            sprintf(respuestaHTTP,
                                            "HTTP/1.1 501 Not Implemented\r\n"
                                            "Server: Servidor de Camila y Beatriz\r\n"
                                            "Connection: close\r\n"
                                            "Content-Length: %d\r\n"
                                            "\r\n"
                                            "%s", (int)strlen(cuerpo), cuerpo);
                                            send(sNuevo, respuestaHTTP, strlen(respuestaHTTP), 0);
                                            escribirLog(&dirRemota, "TCP", fichero, "ERROR 501 Not Implemented");
                                            seguir = 0;
                                        }
                                    }
                                } else {
                                    printf("Petición mal formada: \n");
                                    seguir = 0;
                                } 
                            }
                        
                        }   
                        //cuando se cierra la conexión TCP, el proceso hijo cierra el socket y termina
                        close(sNuevo);
                        exit(0);

                        default:
                            //proceso padre
                            close(sNuevo);
                            break;
                    }

            }
        } 
        
        //si está activo sUDP
        if(FD_ISSET(sUDP, &conjunto)) {
            tamDirRemota = sizeof(dirRemota);
            recibidos = recvfrom(sUDP, datos, sizeof(datos)-1, 0, (struct sockaddr *)&dirRemota, &tamDirRemota);
            if (recibidos == -1) {
                perror("Error al recibir datos UDP");
            } else {
                datos[recibidos] = '\0';
                //la petición tiene que acabar en \r\n\r\n, igual que en TCP
                if(recibidos >= 4 && strcmp(datos + recibidos - 4, "\r\n\r\n") == 0) {
                    printf("Petición UDP recibida: \n%s", datos);

                    //en UDP no miramos el Connection del cliente: no hay conexión que cerrar
                    strcpy(conexion, "Connection: keep-alive\r\nKeep-Alive: timeout=5\r\n");

                    linea = strtok(datos, "\r\n");
                    if (linea == NULL) {
                        printf("Petición UDP mal formada\n");
                    } else {
                        orden = strtok(linea, " "); //la primera palabra es GET
                        fichero = strtok(NULL, " "); //la segunda es el fichero ej: /index.html
                        if (orden == NULL || fichero == NULL) {
                            printf("Petición UDP mal formada\n");
                        } else if(strcmp(orden, "GET") == 0) {
                            //esta bien, es la orden GET
                            printf("Orden UDP: %s, Fichero: %s\n", orden, fichero);

                            f = NULL;
                            if((strlen(fichero) < 200)&&(strstr(fichero, "..") == NULL) ){
                                //si el fichero es distinto de /, abrimos el fichero solicitado
                                sprintf(ruta, "www%s", fichero);
                                f = fopen(ruta, "r");
                            }

                            if (f == NULL) { //404
                                printf("Fichero no encontrado: %s\n", fichero);
                                sprintf(cuerpo, "<html><body><h1>404 Not Found</h1></body></html>");
                                sprintf(respuestaHTTP,
                                        "HTTP/1.1 404 Not Found\r\n"
                                        "Server: Servidor de Camila y Beatriz\r\n"
                                        "%s"
                                        "Content-Length: %d\r\n"
                                        "\r\n"
                                        "%s", conexion, (int)strlen(cuerpo), cuerpo);
                                escribirLog(&dirRemota, "UDP", fichero, "ERROR 404 Not Found");
                            } else { //200
                                leidos = fread(cuerpo, 1, sizeof(cuerpo) - 1, f);
                                fclose(f);
                                cuerpo[leidos] = '\0';

                                sprintf(respuestaHTTP,
                                        "HTTP/1.1 200 OK\r\n"
                                        "Server: Servidor de Camila y Beatriz\r\n"
                                        "%s"
                                        "Content-Length: %d\r\n"
                                        "\r\n", conexion, leidos);
                                strcat(respuestaHTTP, cuerpo);
                                 escribirLog(&dirRemota, "UDP", fichero, "OK");
                            }

                            //UDP necesita sendto y la dirección del cliente
                            if(sendto(sUDP, respuestaHTTP, strlen(respuestaHTTP), 0, (struct sockaddr *)&dirRemota, tamDirRemota) == -1) {
                                perror("Error al enviar la respuesta UDP");
                            }

                        } else { //501
                            printf("Orden UDP no soportada: %s\n", orden);
                            sprintf(cuerpo, "<html><body><h1>501 Not Implemented</h1></body></html>");
                            sprintf(respuestaHTTP,
                                    "HTTP/1.1 501 Not Implemented\r\n"
                                    "Server: Servidor de Camila y Beatriz\r\n"
                                    "Connection: close\r\n"
                                    "Content-Length: %d\r\n"
                                    "\r\n"
                                    "%s", (int)strlen(cuerpo), cuerpo);
                            if(sendto(sUDP, respuestaHTTP, strlen(respuestaHTTP), 0, (struct sockaddr *)&dirRemota, tamDirRemota) == -1) {
                                perror("Error al enviar la respuesta UDP");
                            }
                             escribirLog(&dirRemota, "UDP", fichero, "ERROR 501 Not Implemented");
                        }
                    }
                } else {
                    printf("Petición UDP mal formada\n");
                }
            }
        }
    }

    //el servidor termina al recibir sigint o sigterm
    printf("Servidor finalizando...\n");
    close(ls);
    close(sUDP);    
    return 0;

}
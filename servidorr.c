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

#define PUERTO 7083

int main(int argc, char *argv[]) {   
    // Declaración de las estructuras para la dirección local y remota
    struct sockaddr_in dirLocal, dirRemota;

    // Inicialización de las estructuras de dirección
    memset(&dirLocal, 0, sizeof(dirLocal));
    memset(&dirRemota, 0, sizeof(dirRemota));

    // Configuración de la dirección local del servidor
    dirLocal.sin_family = AF_INET;
    dirLocal.sin_port = htons(PUERTO); // Puerto fijo elegido para el servidor
    dirLocal.sin_addr.s_addr = htonl(INADDR_ANY); // Escucha en todas las interfaces

    char datos[512];

    // Creación del socket UDP
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s == -1) {
        perror("Error al crear el socket");
        return 1;
    }

    // Enlace del socket al puerto 7083
    if (bind(s, (struct sockaddr *)&dirLocal, sizeof(dirLocal)) == -1) {
        perror("Error en el bind");
        close(s);
        return 1;
    }

    printf("Servidor UDP esperando mensajes en el puerto 7083...\n");

    while (1) {
        socklen_t tamDirRemota = sizeof(dirRemota);


        //REVISAR 
        ssize_t recibidos = recvfrom(s, datos, sizeof(char)*512, 0,
                                     (struct sockaddr *)&dirRemota,
                                     &tamDirRemota);

        if (recibidos == -1) {
            perror("Error al recibir datos");
            close(s);
            return 1;
        }


        if (recibidos < 2 || datos[recibidos - 2] != '\r' || datos[recibidos - 1] != '\n') {
            printf("Cadena recibida mal formada\n");

            char error[] = "mal formada\r\n";
            sendto(s, error, strlen(error), 0,
                   (struct sockaddr *)&dirRemota, tamDirRemota);
            continue;
        }

        // Eliminamos \r\n para procesar únicamente el contenido recibido.
        recibidos -= 2;
        datos[recibidos] = '\0';
        printf("Servidor procesó: %s\n", datos);

        if (strcmp(datos, "fin") == 0)
            break;

        char respuesta[] = "recibido\r\n";
        if (sendto(s, respuesta, strlen(respuesta), 0,
                   (struct sockaddr *)&dirRemota, tamDirRemota) == -1) {
            perror("Error al enviar el acuse de recibido");
            close(s);
            return 1;
        }
    }

    close(s);
    return 0;
}
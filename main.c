#include "disco.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

#define MAX_BLOQUES 1048576 //evitar excesos

struct Parametros{

    int tamano_disco_mb;
    int tamano_bloque_kb;
    int metodo;
    int rango_min_kb;
    int rango_max_kb;
    int nro_bloques;
};

static long long bloquesNecesarios(long long tam_kb, int tam_bloque_kb, int metodo){ //calcula la cantidad de bloques que usara cada archivo

    long long bytes_archivo = tam_kb * 1024LL;
    long long bytes_bloque  = (long long)tam_bloque_kb * 1024LL;

    if (metodo == enlazada){
        
        long long bytes_utiles = bytes_bloque - tamano_puntero;
        return (bytes_archivo + bytes_utiles - 1) / bytes_utiles;
    }
    if (metodo == indexada){

        return (bytes_archivo + bytes_bloque - 1) / bytes_bloque + 1;
    }

    return (bytes_archivo + bytes_bloque - 1) / bytes_bloque; //contigua
}

static int verificar(int argc, char *argv[], struct Parametros *p){ 

    //revisar integridad de los args

    if (argc != 6){

        fprintf(stderr, "Error: Deben ingresar 5 argumentos\n");
        return 0;
    }

    const char *nombres[5] = { //para mensaje de error en los argumentos
        "el tamano del disco", "el tamano de bloque", "el metodo",
        "el tamano minimo", "el tamano maximo"
    };

    int valores[5];
    int bien = 1;

    for (int i = 0; i < 5; i++){

        const char *texto = argv[i + 1];

        if (texto[0] == '\0'){

            fprintf(stderr, "Error: %s esta vacio.\n", nombres[i]);
            bien = 0;
            continue;
        }

        if (!isdigit((unsigned char)texto[0])){ //revisa que no tenga simbolos al inicio

            fprintf(stderr, "Error: %s (\"%s\") debe ser un numero entero\n", nombres[i], texto);
            bien = 0;
            continue;
        }

        char *fin;
        errno = 0; //error para numeros muy grandes en strtol
        long valor = strtol(texto, &fin, 10);

        if (*fin != '\0'){

            fprintf(stderr, "Error: %s (\"%s\") contiene caracteres no numericos\n", nombres[i], texto);
            bien = 0;
            continue;
        }
        if (errno == ERANGE || valor > INT_MAX){

            fprintf(stderr, "Error: %s (\"%s\") es demasiado grande\n", nombres[i], texto);
            bien = 0;
            continue;
        }

        valores[i] = (int)valor;
    }

    if (!bien) return 0;

    p->tamano_disco_mb  = valores[0];
    p->tamano_bloque_kb = valores[1];
    p->metodo           = valores[2];
    p->rango_min_kb     = valores[3];
    p->rango_max_kb     = valores[4];

    // revisa datos segun su naturaleza

    if (p->tamano_disco_mb <= 0){

        fprintf(stderr, "Error: el tamano del disco debe ser > 0 MB\n");
        bien = 0;
    }
    if (p->tamano_bloque_kb <= 0){

        fprintf(stderr, "Error: el tamano de bloque debe ser > 0 KB\n");
        bien = 0;
    }
    if (p->metodo != contigua && p->metodo != enlazada && p->metodo != indexada){

        fprintf(stderr, "Error: el metodo debe ser 0 (contigua), 1 (enlazada) o 2 (indexada)\n");
        bien = 0;
    }
    if (p->rango_min_kb <= 0){

        fprintf(stderr, "Error: el tamano minimo de archivo debe ser > 0 KB\n");
        bien = 0;
    }
    if (p->rango_max_kb < p->rango_min_kb){

        fprintf(stderr, "Error: el tamano maximo (%d KB) es menor que el minimo (%d KB)\n", p->rango_max_kb, p->rango_min_kb);
        bien = 0;
    }

    if (!bien) return 0;

    // coherencia de datos entre si

    long long disco_kb = (long long)p->tamano_disco_mb * 1024LL;

    if (p->tamano_bloque_kb > disco_kb){

        fprintf(stderr, "Error: el bloque (%d KB) es mas grande que el disco (%lld KB)\n", p->tamano_bloque_kb, disco_kb);
        return 0;
    }

    long long nro_bloques = disco_kb / p->tamano_bloque_kb;

    if (nro_bloques > MAX_BLOQUES){
        fprintf(stderr, "Error: los datos ingresados superan el limite de bloques (%d)\n", MAX_BLOQUES);
        return 0;
    }

    long long bloques_max = bloquesNecesarios(p->rango_max_kb, p->tamano_bloque_kb, p->metodo); 

    if (bloques_max > nro_bloques){ //verifica que un archivo grande no supere la cantidad de bloques

        fprintf(stderr, "Error: un archivo de %d KB supera la cantidad de bloques del disco (%lld)\n", p->rango_max_kb, nro_bloques);
        return 0;
    }

    //los punteros a los bloques de datos deben caber en un solo bloque indice
    if (p->metodo == indexada){

        long long capacidad_indice = (long long)p->tamano_bloque_kb * 1024LL / tamano_puntero;
        long long bloques_datos = bloques_max - 1;

        if (bloques_datos > capacidad_indice){

            fprintf(stderr, "Error: un archivo de %d KB necesita %lld punteros y un bloque indice solo admite %lld.\n", 
                p->rango_max_kb, bloques_datos, capacidad_indice);
            return 0;
        }
    }

    p->nro_bloques = (int)nro_bloques;
    return 1;
}

static int inicializarDisco(struct Disco *d, const struct Parametros *p){ //deja todos los bloques libres y reserva espacio para los archivos

    d->tamano = p->tamano_disco_mb;
    d->tamano_bloques = p->tamano_bloque_kb;
    d->nro_bloques = p->nro_bloques;
    d->metodo_asignacion = p->metodo;
    d->num_libres = p->nro_bloques;
    d->archivos_creados = 0;

    //cada archivo usa minimo un bloque asi que nunca habran mas archivos que bloques
    d->cantidad_archivos_disp = p->nro_bloques;

    d->bloque = malloc(sizeof(struct Bloque) * d->nro_bloques);

    if (d->bloque == NULL){

        fprintf(stderr, "Error: no se pudo reservar memoria para los bloques\n");
        return 0;
    }

    d->archivo = malloc(sizeof(struct Archivo) * d->cantidad_archivos_disp);

    if (d->archivo == NULL){

        fprintf(stderr, "Error: no se pudo reservar memoria para los archivos\n");
        free(d->bloque);
        return 0;
    }

    for (int i = 0; i < d->nro_bloques; i++){

        d->bloque[i].id = i;
        d->bloque[i].estado = libre;
        d->bloque[i].id_sig_bloque = -1;
        d->bloque[i].tabla_index = NULL;
        d->bloque[i].cantidad_index = 0;
    }

    for (int i = 0; i < d->cantidad_archivos_disp; i++){

        d->archivo[i].id = i;
        d->archivo[i].tamano = 0;
        d->archivo[i].base = -1;
        d->archivo[i].cantidad_bloques = 0;
        d->archivo[i].activo = 0;
    }

    return 1;
}

static void inicializarEstadisticas(struct Estadisticas *e){

    e->archivos_eliminados = 0;
    e->accesos_totales = 0;
    e->consultas = 0;

    e->suma_fragmentacion = 0.0;
    e->max_fragmentacion = 0.0;
    e->muestras_fragmentacion = 0;
}

static void liberarDisco(struct Disco *d){ //libera la memoria usada al terminar

    for (int i = 0; i < d->nro_bloques; i++){

        free(d->bloque[i].tabla_index); //solo tiene algo en los bloques indice
    }

    free(d->bloque);
    free(d->archivo);
}

static int asignarContigua(struct Disco *d, int cantidad){ //busca el primer hueco libre donde quepa el archivo (first fit)

    int inicio = -1;
    int seguidos = 0;

    for (int i = 0; i < d->nro_bloques; i++){

        if (d->bloque[i].estado == ocupado){

            seguidos = 0; //se corta el hueco
            continue;
        }

        if (seguidos == 0) inicio = i;
        seguidos++;

        if (seguidos == cantidad){

            for (int j = inicio; j < inicio + cantidad; j++){

                d->bloque[j].estado = ocupado;
            }

            d->num_libres -= cantidad;
            return inicio; //primer bloque del archivo
        }
    }

    return -1; //no hay hueco del tamano necesario
}

static void liberarContigua(struct Disco *d, const struct Archivo *a){ //libera desde la base los bloques seguidos del archivo

    for (int i = a->base; i < a->base + a->cantidad_bloques; i++){

        d->bloque[i].estado = libre;
    }

    d->num_libres += a->cantidad_bloques;
}

int main(int argc, char *argv[]){

    struct Parametros p;

    if (!verificar(argc, argv, &p)){
        return 1; //error
    }

    printf("Parametros ingresados exitosamente\n");

    struct Disco disco;
    struct Estadisticas est;

    if (!inicializarDisco(&disco, &p)){
        return 1;
    }

    inicializarEstadisticas(&est);

    const char *metodos[3] = {"contigua", "enlazada", "indexada"};

    printf("Disco de %d MB dividido en %d bloques de %d KB\n", disco.tamano, disco.nro_bloques, disco.tamano_bloques);
    printf("Metodo de asignacion: %s\n", metodos[disco.metodo_asignacion]);
    printf("Archivos entre %d KB y %d KB\n", p.rango_min_kb, p.rango_max_kb);

    // falta la simulacion

    liberarDisco(&disco);

    return 0;
}
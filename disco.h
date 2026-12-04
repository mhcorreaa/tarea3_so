#ifndef DISCO_H
#define DISCO_H

#define contigua 0
#define enlazada 1
#define indexada 2 

#define tamano_puntero 4 // 4B para los punteros en asignacion enlazada e indexada

#define ocupado 1
#define libre 0

struct Bloque{

    int id;
    int estado; //libre 0 ocupado 1

    int id_sig_bloque; //para metodo enlazado, -1 = final

    int *tabla_index; //para metodo indexado
    int cantidad_index;
};

struct Archivo{

    int id;
    int tamano; //en KB
    int base; // donde parte en disco
    int cantidad_bloques;
    int activo; //1 si existe, 0 si fue eliminado
};

struct Disco{

    int tamano; //en MB
    int tamano_bloques; // en KB
    int nro_bloques;
    int metodo_asignacion;
    int num_libres; //cantidad de bloques libres
    int cantidad_archivos_disp; //cantidad de archivos que pueden existir en el disco

    struct Bloque *bloque;
    struct Archivo *archivo; 

    int archivos_creados;

};

struct Estadisticas{

    int archivos_eliminados;
    int accesos_totales;        
    int consultas;              // cantidad de accesos a posiciones logicas (divisor para el promedio de consultas)

    double suma_fragmentacion;  // para el promedio de fragmentacion externa
    double max_fragmentacion;   // peor valor de fragmentacion
    int muestras_fragmentacion; // cantidad de veces que se midio (divisor para el proemdio de fragmentacion)
};

#endif

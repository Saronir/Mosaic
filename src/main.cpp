#include "window.h"
#include <QApplication>
#include <QMessageBox>
#include <QImageReader>
#include <exception>
int main(int argc,char **argv){
    QApplication app(argc,argv);app.setApplicationName("Mosaic");app.setOrganizationName("Mosaic");
    QImageReader::setAllocationLimit(192);
    try{Window window;window.show();return app.exec();}catch(const std::exception &e){QMessageBox::critical(nullptr,"Mosaic startup",e.what());return 1;}
}

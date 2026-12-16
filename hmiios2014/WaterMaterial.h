#ifndef WATERMATERIAL_H
#define WATERMATERIAL_H

class QSGNode;

void applyWaterMaterial(QSGNode* geometry, float time, float pixelRatio);
void updateWaterMaterial(QSGNode* geometry, float time, float pixelRatio);

#endif
